"""What the checkers know about the repository: its files, its solution and its projects.

CheckProjectFiles.py and RunClangTidy.py both read a .vcxproj through this module, so that the
static check and the linter cannot disagree about what a project file says. Standard library only.

The reader is deliberately narrow. It understands the conditions a Visual Studio project file
actually carries -- '$(Configuration)|$(Platform)'=='Debug|x64' and its two halves -- and reports
anything else as unreadable instead of guessing. It does not follow imports: AGENTS.md R16 wants
the settings stated in the project file, and a setting the reader cannot see is one the checker
cannot vouch for.
"""

from __future__ import annotations

import re
import subprocess
import xml.etree.ElementTree as ElementTree
from dataclasses import dataclass, field
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

# AGENTS.md §3 and ADR-003: x64 and ARM64 are the platforms, and Debug and Release the configurations.
# A "build" is one of the four pairs, spelled the way a project file spells it: "Debug|x64".
CONFIGURATIONS = ("Debug", "Release")
PLATFORMS = ("x64", "ARM64")
PLATFORM = "x64"  # the one CI builds, and so the one that is linted
BUILDS = tuple(f"{configuration}|{platform}" for configuration in CONFIGURATIONS for platform in PLATFORMS)
# Root folders that hold no source of ours. Design/ carries reference material beside the documents,
# and packages/ is what NuGet restored -- which is not there at all unless somebody committed it.
NOT_SOURCE_DIRECTORIES = frozenset({"Design", "packages"})
TESTS_DIRECTORY = "Tests"  # AGENTS.md §2: a test project sits at Tests/<Project>Tests/


def build_of(configuration: str, platform: str) -> str:
  return f"{configuration}|{platform}"


# Folders the build writes into a project directory (AGENTS.md §2). Nobody wrote what is in them, so
# no checker reads it: CompiledShader/ is the shader compiler's, and "Generated Files/" is where
# C++/WinRT puts its projection headers -- well over a thousand of them, in the SDK's style.
GENERATED_SUBDIRECTORIES = frozenset({"CompiledShader", "Generated Files"})

# Items that name something other than a file. <ProjectCapability Include="Msix"/> switches on a
# Visual Studio feature; reading "Msix" as a path reports a file that was never meant to exist.
NON_FILE_ITEMS = frozenset({"ProjectCapability"})

_BOTH = re.compile(r"^\s*'\$\(Configuration\)\|\$\(Platform\)'\s*==\s*'([^'|]*)\|([^'|]*)'\s*$")
_CONFIGURATION_ONLY = re.compile(r"^\s*'\$\(Configuration\)'\s*==\s*'([^'|]*)'\s*$")
_PLATFORM_ONLY = re.compile(r"^\s*'\$\(Platform\)'\s*==\s*'([^'|]*)'\s*$")


class ModelError(Exception):
  """The tree cannot be read at all: git is missing, or a project file is not well-formed XML."""


# ── Files ────────────────────────────────────────────────────────────────────────────────────


def _git(root: Path, *arguments: str) -> list[str]:
  try:
    result = subprocess.run(["git", "-C", str(root), *arguments], capture_output=True, check=False)
  except OSError as error:
    raise ModelError(f"git could not be started: {error}") from error
  if result.returncode != 0:
    raise ModelError(f"git {' '.join(arguments)} failed: {result.stderr.decode(errors='replace').strip()}")
  return [entry for entry in result.stdout.decode("utf-8", errors="replace").split("\0") if entry]


def list_files(root: Path) -> list[str]:
  """Every file git would show: tracked, or untracked and not ignored. Relative, with forward slashes.

  Build output is ignored by .gitignore, so it is skipped here without a second list to keep in step.
  """
  names = set(_git(root, "ls-files", "-z", "--cached", "--others", "--exclude-standard"))
  return sorted(name for name in names if (root / name).is_file())


def list_tracked_files(root: Path) -> list[str]:
  return sorted(_git(root, "ls-files", "-z", "--cached"))


def is_generated(name: str) -> bool:
  """Whether a file sits in a folder the build writes. Takes a path with forward slashes."""
  return not GENERATED_SUBDIRECTORIES.isdisjoint(name.split("/")[:-1])


# ── Solution ─────────────────────────────────────────────────────────────────────────────────


@dataclass
class Solution:
  path: str
  projects: list[str] = field(default_factory=list)
  platforms: set[str] = field(default_factory=set)
  build_types: set[str] = field(default_factory=set)


def find_solutions(files: list[str]) -> list[str]:
  return [name for name in files if "/" not in name and name.lower().endswith((".slnx", ".sln"))]


def _local(tag: str) -> str:
  return tag.rsplit("}", 1)[-1]


def _parse(root: Path, relative: str) -> ElementTree.Element:
  try:
    return ElementTree.parse(root / relative).getroot()
  except (ElementTree.ParseError, OSError) as error:
    raise ModelError(f"{relative}: {error}") from error


def load_solution(root: Path, relative: str) -> Solution:
  solution = Solution(relative)
  if relative.lower().endswith(".slnx"):
    for element in _parse(root, relative).iter():
      tag = _local(element.tag)
      if tag == "Project" and element.get("Path"):
        solution.projects.append(element.get("Path", "").replace("\\", "/"))
      elif tag == "Platform":
        # <Platform Name="x64"/> declares one; <Platform Solution="*|x64" Project="x64"/> maps one.
        for name in (element.get("Name"), element.get("Project")):
          if name:
            solution.platforms.add(name)
      elif tag == "BuildType" and element.get("Name"):
        solution.build_types.add(element.get("Name", ""))
    return solution

  try:
    text = (root / relative).read_text(encoding="utf-8-sig", errors="replace")
  except OSError as error:
    raise ModelError(f"{relative}: {error}") from error
  for match in re.finditer(r'^Project\("\{[^}]*\}"\)\s*=\s*"[^"]*",\s*"([^"]*)"', text, re.MULTILINE):
    if match.group(1).lower().endswith(".vcxproj"):
      solution.projects.append(match.group(1).replace("\\", "/"))
  for match in re.finditer(r"^\s*([A-Za-z0-9 ]+)\|([A-Za-z0-9 ]+?)\s*=", text, re.MULTILINE):
    solution.build_types.add(match.group(1).strip())
    solution.platforms.add(match.group(2).strip())
  return solution


# ── Project ──────────────────────────────────────────────────────────────────────────────────


@dataclass
class Item:
  kind: str  # ClCompile, ClInclude, FXCompile, ...
  include: str  # as written in the project file
  path: str  # the same, with forward slashes; relative to the project directory
  configurations: set[str] = field(default_factory=set)  # the builds the item is part of
  metadata: dict[str, dict[str, str]] = field(default_factory=dict)  # build -> name -> value


@dataclass
class Project:
  path: str  # Engine/Engine.vcxproj
  directory: str  # Engine
  name: str  # Engine
  configurations: list[str] = field(default_factory=list)  # "Debug|x64", as declared
  properties: dict[str, dict[str, str]] = field(default_factory=dict)  # build -> name -> value
  definitions: dict[str, dict[str, dict[str, str]]] = field(default_factory=dict)  # build -> tool -> ...
  items: list[Item] = field(default_factory=list)
  imports: list[str] = field(default_factory=list)
  unreadable: list[str] = field(default_factory=list)
  condition_platforms: set[str] = field(default_factory=set)

  def effective(self, item: Item, configuration: str) -> dict[str, str]:
    """An item's settings in one build: the project's defaults, then the item's own."""
    defaults = self.definitions.get(configuration, {}).get(item.kind, {})
    merged = dict(defaults)
    for name, value in item.metadata.get(configuration, {}).items():
      merged[name] = value.replace(f"%({name})", defaults.get(name, ""))
    return merged

  def items_of(self, kind: str) -> list[Item]:
    return [item for item in self.items if item.kind == kind]


def _applies(condition: str | None, build: str) -> bool | None:
  """Whether an MSBuild condition holds for one build, "Debug|x64". None when it cannot be read."""
  if condition is None or not condition.strip():
    return True
  configuration, platform = build.split("|")
  match = _BOTH.match(condition)
  if match:
    return match.group(1) == configuration and match.group(2) == platform
  match = _CONFIGURATION_ONLY.match(condition)
  if match:
    return match.group(1) == configuration
  match = _PLATFORM_ONLY.match(condition)
  if match:
    return match.group(1) == platform
  return None


def _holds(project: Project, build: str, *conditions: str | None) -> bool:
  for condition in conditions:
    verdict = _applies(condition, build)
    if verdict is None:
      if condition not in project.unreadable:
        project.unreadable.append(condition or "")
      return False
    if not verdict:
      return False
  return True


def _note_platforms(project: Project, condition: str | None) -> None:
  if not condition:
    return
  for pattern in (_BOTH, _PLATFORM_ONLY):
    match = pattern.match(condition)
    if match:
      project.condition_platforms.add(match.group(match.lastindex or 1))


def load_project(root: Path, relative: str) -> Project:
  directory = relative.rsplit("/", 1)[0] if "/" in relative else ""
  project = Project(path=relative, directory=directory, name=Path(relative).stem)
  for build in BUILDS:
    project.properties[build] = {}
    project.definitions[build] = {}

  for element in _parse(root, relative):
    tag = _local(element.tag)
    group_condition = element.get("Condition")

    if tag == "Import":
      project.imports.append(element.get("Project", ""))
      continue
    if tag == "ImportGroup":
      project.imports.extend(child.get("Project", "") for child in element if _local(child.tag) == "Import")
      continue

    _note_platforms(project, group_condition)
    for child in element:
      _note_platforms(project, child.get("Condition"))
      for grandchild in child:
        _note_platforms(project, grandchild.get("Condition"))

    if tag == "PropertyGroup":
      for build in BUILDS:
        for child in element:
          if _holds(project, build, group_condition, child.get("Condition")):
            project.properties[build][_local(child.tag)] = (child.text or "").strip()

    elif tag == "ItemDefinitionGroup":
      for build in BUILDS:
        for tool in element:
          if not _holds(project, build, group_condition, tool.get("Condition")):
            continue
          settings = project.definitions[build].setdefault(_local(tool.tag), {})
          for setting in tool:
            if _holds(project, build, setting.get("Condition")):
              settings[_local(setting.tag)] = (setting.text or "").strip()

    elif tag == "ItemGroup":
      if element.get("Label") == "ProjectConfigurations":
        project.configurations.extend(child.get("Include", "") for child in element)
        continue
      for child in element:
        kind = _local(child.tag)
        if kind in NON_FILE_ITEMS:
          continue
        include = child.get("Include")
        if include is None:
          project.unreadable.append(f"<{kind}> without an Include attribute")
          continue
        item = Item(kind=kind, include=include, path=include.replace("\\", "/"))
        for build in BUILDS:
          if not _holds(project, build, group_condition, child.get("Condition")):
            continue
          item.configurations.add(build)
          values = item.metadata.setdefault(build, {})
          for setting in child:
            if _holds(project, build, setting.get("Condition")):
              values[_local(setting.tag)] = (setting.text or "").strip()
        project.items.append(item)

  return project


# ── Filters ──────────────────────────────────────────────────────────────────────────────────


@dataclass
class Filters:
  path: str
  declared: dict[str, bool] = field(default_factory=dict)  # filter name -> it selects by extension
  items: dict[tuple[str, str], str | None] = field(default_factory=dict)  # (kind, path) -> filter name


def load_filters(root: Path, relative: str) -> Filters:
  filters = Filters(relative)
  for element in _parse(root, relative):
    if _local(element.tag) != "ItemGroup":
      continue
    for child in element:
      kind = _local(child.tag)
      include = child.get("Include")
      if include is None or kind in NON_FILE_ITEMS:
        continue
      if kind == "Filter":
        filters.declared[include] = any(_local(part.tag) == "Extensions" for part in child)
        continue
      name = None
      for part in child:
        if _local(part.tag) == "Filter":
          name = (part.text or "").strip()
      filters.items[(kind, include.replace("\\", "/"))] = name
  return filters
