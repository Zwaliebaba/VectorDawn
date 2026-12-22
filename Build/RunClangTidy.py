#!/usr/bin/env python3
"""Run clang-tidy over every hand-written translation unit in the solution (AGENTS.md §1, §6).

  python Build/RunClangTidy.py                         the whole tree
  python Build/RunClangTidy.py Engine/SceneTarget.cpp  only the files named
  python Build/RunClangTidy.py --shard 1/2             the first of two halves, which CI runs side by side

There is no compile database: the command line for each file is read from its .vcxproj, in the
Debug|x64 configuration, and handed to clang's MSVC driver (--driver-mode=cl). Headers are linted
through the translation units that include them, filtered by /.clang-tidy's HeaderFilterRegex.

What is passed on is what decides how the code PARSES -- language standard, conformance, floating
point, instruction set, runtime library, definitions and include directories. The warning level is
not: /W4 and /WX are MSVC's gate, and clang's reading of them reports a different set of findings.

On Windows this needs a Developer PowerShell. INCLUDE is what makes the CRT and the Windows SDK
visible to clang; without it every system header is an error and no finding means anything.

The version is pinned as CLANG_TIDY_VERSION in .github/workflows/build.yml, and this script says so
when the binary it found is a different one: `python -m pip install clang-tidy==<that version>`.

Exit status: 0 clean, 1 findings, 2 clang-tidy could not be run.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import ProjectModel
from ProjectModel import Item, Project

CONFIGURATION = "Debug"  # the configuration CI builds, and so the one that is linted
BUILD = ProjectModel.build_of(CONFIGURATION, ProjectModel.PLATFORM)
WORKFLOW = ".github/workflows/build.yml"

FLOATING_POINT = {"precise": "/fp:precise", "strict": "/fp:strict", "fast": "/fp:fast"}
INSTRUCTION_SET = {
  "advancedvectorextensions": "/arch:AVX",
  "advancedvectorextensions2": "/arch:AVX2",
  "advancedvectorextensions512": "/arch:AVX512",
}
RUNTIME_LIBRARY = {
  "multithreadeddebugdll": "/MDd",
  "multithreadeddll": "/MD",
  "multithreadeddebug": "/MTd",
  "multithreaded": "/MT",
}


PACKAGES_DIRECTORY = "packages"  # beside the solution: restored by NuGet, never committed (AGENTS.md R14)


class ToolError(Exception):
  """clang-tidy cannot be given a meaningful command line."""


def _values(value: str) -> list[str]:
  return [part.strip() for part in value.split(";") if part.strip() and not part.strip().startswith("%(")]


def expand(text: str, root: Path, project: Project) -> str:
  """Replace the MSBuild macros a project file uses in a path."""
  known = {
    "SolutionDir": str(root) + os.sep,
    "ProjectDir": str(root / project.directory) + os.sep,
    "Configuration": CONFIGURATION,
    "Platform": ProjectModel.PLATFORM,
  }

  def replace(match: re.Match[str]) -> str:
    name = match.group(1)
    if name in known:
      return known[name]
    value = os.environ.get(name) or os.environ.get(name.upper())
    if value is None:
      raise ToolError(f"{project.path}: cannot expand $({name}); it is not set in the environment")
    return value if value.endswith(("\\", "/")) else value + os.sep

  return re.sub(r"\$\(([A-Za-z_][A-Za-z0-9_]*)\)", replace, text)


def compile_arguments(root: Path, project: Project, item: Item) -> list[str]:
  """The clang-cl command line that mirrors what the .vcxproj sets for one file."""
  settings = project.effective(item, BUILD)
  properties = project.properties[BUILD]
  arguments = ["--driver-mode=cl", "/nologo", "/EHsc"]

  standard = settings.get("LanguageStandard", "").lower()
  if standard.startswith("stdcpp"):
    arguments.append("/std:c++" + standard[len("stdcpp") :])
  if settings.get("ConformanceMode", "").lower() == "true":
    arguments.append("/permissive-")
  for table, name in ((FLOATING_POINT, "FloatingPointModel"), (INSTRUCTION_SET, "EnableEnhancedInstructionSet")):
    switch = table.get(settings.get(name, "").lower())
    if switch:
      arguments.append(switch)

  debug_runtime = properties.get("UseDebugLibraries", "").lower() == "true"
  default_runtime = "multithreadeddebugdll" if debug_runtime else "multithreadeddll"
  arguments.append(RUNTIME_LIBRARY.get(settings.get("RuntimeLibrary", default_runtime).lower(), "/MD"))

  if properties.get("CharacterSet", "").lower() == "unicode":
    arguments += ["/DUNICODE", "/D_UNICODE"]
  if properties.get("ConfigurationType", "").lower() == "dynamiclibrary":
    arguments.append("/D_WINDLL")
  arguments += ["/D" + definition for definition in _values(settings.get("PreprocessorDefinitions", ""))]
  for directory in _values(settings.get("AdditionalIncludeDirectories", "")):
    arguments.append("/I" + expand(directory, root, project).rstrip("\\/"))
  arguments += ["/I" + str(directory) for directory in package_include_directories(root, project)]
  arguments += ["/FI" + name for name in _values(settings.get("ForcedIncludeFiles", ""))]
  return arguments


def package_include_directories(root: Path, project: Project) -> list[Path]:
  """The include/ folder of every restored package the project imports.

  A native NuGet package puts its headers on the include path from the .targets file the project
  imports, and this reader does not follow imports. The convention those packages share is an
  include/ folder beside that file, so that is where to look. A package that is not restored has
  no such folder and adds nothing: the missing header is then reported by clang-tidy itself.
  """
  directories: list[Path] = []
  for imported in project.imports:
    parts = imported.replace("\\", "/").split("/")
    if PACKAGES_DIRECTORY not in parts:
      continue
    directory = (root / project.directory).joinpath(*parts[:-1]).resolve() / "include"
    if directory.is_dir() and directory not in directories:
      directories.append(directory)
  return directories


def translation_units(root: Path, files: list[str]) -> list[tuple[Project, Item]]:
  """Every <ClCompile> of every project in the solution, in the configuration that is linted."""
  units: list[tuple[Project, Item]] = []
  for solution_path in ProjectModel.find_solutions(files)[:1]:
    for project_path in ProjectModel.load_solution(root, solution_path).projects:
      if project_path not in files:
        continue
      project = ProjectModel.load_project(root, project_path)
      units += [(project, item) for item in project.items_of("ClCompile") if BUILD in item.configurations]
  return units


def parse_shard(text: str) -> tuple[int, int]:
  """'2/3' is the second of three parts."""
  match = re.fullmatch(r"(\d+)/(\d+)", text)
  if not match or not 1 <= int(match.group(1)) <= int(match.group(2)):
    raise argparse.ArgumentTypeError(f"'{text}' is not a part such as 1/2")
  return int(match.group(1)), int(match.group(2))


def take_shard(units: list[tuple[Project, Item]], shard: tuple[int, int]) -> list[tuple[Project, Item]]:
  """One part of the units. They are dealt out in turn, so a project of slow files is spread over all parts."""
  index, count = shard
  return units[index - 1 :: count]


def tool_version(executable: str) -> str | None:
  try:
    result = subprocess.run([executable, "--version"], capture_output=True, text=True, check=False)
  except OSError:
    return None
  match = re.search(r"version (\d+\.\d+\.\d+)", result.stdout)
  return match.group(1) if match else None


def pinned_version(root: Path) -> str | None:
  try:
    text = (root / WORKFLOW).read_text(encoding="utf-8")
  except OSError:
    return None
  match = re.search(r"^\s*CLANG_TIDY_VERSION:\s*([0-9.]+)\s*$", text, re.MULTILINE)
  return match.group(1) if match else None


def main(arguments: list[str] | None = None) -> int:
  parser = argparse.ArgumentParser(description="Run clang-tidy over every translation unit (AGENTS.md §1).")
  parser.add_argument("files", nargs="*", help="only these translation units, as <Project>/<File>.cpp")
  parser.add_argument("--clang-tidy", default="clang-tidy", metavar="EXE", help="the clang-tidy binary to run")
  parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4, help="how many files to lint at once")
  parser.add_argument(
    "--shard", type=parse_shard, default=(1, 1), metavar="N/COUNT", help="lint only the Nth of COUNT parts of the tree"
  )
  parser.add_argument(
    "--root", type=Path, default=ProjectModel.REPO_ROOT, help="the tree to lint (default: this repository)"
  )
  options = parser.parse_args(arguments)
  root = options.root.resolve()

  for stream in (sys.stdout, sys.stderr):
    if hasattr(stream, "reconfigure"):
      stream.reconfigure(encoding="utf-8", errors="replace")

  try:
    units = translation_units(root, ProjectModel.list_files(root))
  except ProjectModel.ModelError as error:
    print(f"RunClangTidy: {error}", file=sys.stderr)
    return 2
  if options.files:
    wanted = {name.replace("\\", "/") for name in options.files}
    known = {f"{project.directory}/{item.path}" for project, item in units}
    for name in sorted(wanted - known):
      print(f"RunClangTidy: '{name}' is not a translation unit of any project in the solution.", file=sys.stderr)
    if wanted - known:
      return 2
    units = [(project, item) for project, item in units if f"{project.directory}/{item.path}" in wanted]
  total = len(units)
  units = take_shard(units, options.shard)
  if not units:
    print("RunClangTidy: no translation units in the tree yet; nothing to lint.")
    return 0

  version = tool_version(options.clang_tidy)
  if version is None:
    print(f"RunClangTidy: could not run '{options.clang_tidy}'. Name the binary with --clang-tidy.", file=sys.stderr)
    return 2
  if os.name == "nt" and not os.environ.get("INCLUDE"):
    print("RunClangTidy: INCLUDE is not set. Run this from a Developer PowerShell.", file=sys.stderr)
    return 2
  part = "" if len(units) == total else f" of {total}, part {options.shard[0]}/{options.shard[1]}"
  print(f"RunClangTidy: clang-tidy {version}, {len(units)} translation unit(s){part}.")
  pinned = pinned_version(root)
  if pinned and version != pinned:
    print(
      f"RunClangTidy: NOTE: this is not the pinned {pinned}. A finding or a clean run under another "
      "version settles nothing; CI's answer is the one that counts."
    )

  def lint(unit: tuple[Project, Item]) -> tuple[str, int, str]:
    project, item = unit
    name = f"{project.directory}/{item.path}"
    command = [options.clang_tidy, "--quiet", name, "--", *compile_arguments(root, project, item)]
    result = subprocess.run(command, cwd=root, capture_output=True, text=True, errors="replace", check=False)
    return name, result.returncode, (result.stdout + result.stderr).strip()

  try:
    with ThreadPoolExecutor(max_workers=max(1, options.jobs)) as pool:
      results = list(pool.map(lint, units))
  except ToolError as error:
    print(f"RunClangTidy: {error}", file=sys.stderr)
    return 2

  failed = [(name, output) for name, status, output in results if status != 0]
  for name, output in failed:
    print(f"── {name} " + "─" * max(4, 100 - len(name)))
    print(output)
  if failed:
    print(f"RunClangTidy: {len(failed)} of {len(units)} translation unit(s) have findings.")
    return 1
  print("RunClangTidy: clean.")
  return 0


if __name__ == "__main__":
  sys.exit(main())
