#!/usr/bin/env python3
"""Check that every C++ file is formatted to /.clang-format (AGENTS.md §4).

  python Build/CheckFormat.py                                  the whole tree
  python Build/CheckFormat.py --fix                            rewrite the offenders in place
  python Build/CheckFormat.py --clang-format clang-format-18   name the binary

The answer that counts is the Linux CI job's, on the pinned release below. clang-format's output
changes between releases -- 18 and 22 break a long argument list in different places -- so this
script prints the version it ran and says so when it is not the pinned one. Compare that line
first when a local run and CI disagree.

Exit status: 0 formatted (or fixed), 1 offenders, 2 clang-format could not be run.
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

# What the CI job installs from pip (.github/workflows/checks.yml reads the number from here).
PINNED_VERSION = "18.1.3"

CPP_EXTENSIONS = (".h", ".cpp")
NOT_SOURCE_DIRECTORIES = ProjectModel.NOT_SOURCE_DIRECTORIES  # reference material, not built by the solution


def cpp_files(root: Path) -> list[str]:
  return [
    name
    for name in ProjectModel.list_files(root)
    if name.endswith(CPP_EXTENSIONS)
    and not ProjectModel.is_generated(name)  # build output (AGENTS.md §2)
    and name.split("/")[0] not in NOT_SOURCE_DIRECTORIES
  ]


def tool_version(executable: str) -> str | None:
  try:
    result = subprocess.run([executable, "--version"], capture_output=True, text=True, check=False)
  except OSError:
    return None
  match = re.search(r"version (\d+\.\d+\.\d+)", result.stdout)
  return match.group(1) if match else None


def first_difference(root: Path, executable: str, name: str) -> int | None:
  """The first line clang-format would change, or None when the file is already formatted."""
  result = subprocess.run(
    [executable, "--style=file", "--dry-run", "--Werror", name], cwd=root, capture_output=True, text=True, check=False
  )
  if result.returncode == 0:
    return None
  match = re.search(r":(\d+):\d+: (?:error|warning)", result.stderr)
  return int(match.group(1)) if match else 0


def main(arguments: list[str] | None = None) -> int:
  parser = argparse.ArgumentParser(description="Check C++ formatting against /.clang-format (AGENTS.md §4).")
  parser.add_argument("--fix", action="store_true", help="rewrite the offenders in place")
  parser.add_argument("--clang-format", default="clang-format", metavar="EXE", help="the clang-format binary to run")
  parser.add_argument(
    "--root", type=Path, default=ProjectModel.REPO_ROOT, help="the tree to check (default: this repository)"
  )
  options = parser.parse_args(arguments)
  root = options.root.resolve()

  try:
    files = cpp_files(root)
  except ProjectModel.ModelError as error:
    print(f"CheckFormat: {error}", file=sys.stderr)
    return 2
  if not files:
    print("CheckFormat: no C++ files in the tree yet; nothing to check.")
    return 0

  version = tool_version(options.clang_format)
  if version is None:
    print(f"CheckFormat: could not run '{options.clang_format}'. Name the binary with --clang-format.", file=sys.stderr)
    return 2
  print(f"CheckFormat: clang-format {version}, {len(files)} file(s).")
  if version != PINNED_VERSION:
    print(
      f"CheckFormat: NOTE: this is not the pinned {PINNED_VERSION}. The output changes between releases, "
      "and the Linux CI job is the answer that counts."
    )

  with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool:
    lines = list(pool.map(lambda name: first_difference(root, options.clang_format, name), files))
  offenders = [(name, line) for name, line in zip(files, lines, strict=True) if line is not None]

  if options.fix:
    for name, _ in offenders:
      result = subprocess.run([options.clang_format, "--style=file", "-i", name], cwd=root, check=False)
      if result.returncode != 0:
        print(f"CheckFormat: clang-format failed on {name}.", file=sys.stderr)
        return 2
      print(f"{name}: reformatted")
    print(f"CheckFormat: {len(offenders)} file(s) rewritten.")
    return 0

  for name, line in offenders:
    print(f"{name}:{line}: not formatted to /.clang-format" if line else f"{name}: not formatted to /.clang-format")
  if offenders:
    print(f"CheckFormat: {len(offenders)} file(s) need formatting. Run with --fix and commit the result.")
    return 1
  print("CheckFormat: every file is formatted.")
  return 0


if __name__ == "__main__":
  sys.exit(main())
