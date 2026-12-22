#!/usr/bin/env python3
"""Check the build shape and the project registries.

The rules are AGENTS.md's; this script is where the ones no compiler and no linter can see get run:

  §1 R2    a type name carries no prefix and no affix
  §1 R7    file names, and every source file registered in its .vcxproj and its .filters
  §1 R11   one spelling per family in identifiers and file names
  §2       flat project directories, shader names, functional filters, no tracked build output
  §3       x64 and ARM64 only, the compiler settings, and the four builds agreeing: Debug and
           Release on everything that is not about optimisation, x64 and ARM64 on everything but
           the instruction set -- the static check that stands in for the builds CI does not run
  R14      every package a project imports is in its packages.config and has an ADR
  ADR-052  the game's copy of a model is the model in Design/Art

It also compares .clang-tidy's HeaderFilterRegex against the solution, because a project missing
from that expression is a project whose headers are linted by nothing, silently.

  python Build/CheckProjectFiles.py            the whole tree
  python Build/CheckProjectFiles.py --root X   another tree (the self-tests use this)

Exit status: 0 clean, 1 findings, 2 the tree could not be read.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import ProjectModel
from ProjectModel import BUILDS, CONFIGURATIONS, PLATFORMS, TESTS_DIRECTORY, Filters, Project, build_of

Finding = tuple[str, int, str, str]  # path, line (0 when there is none), rule, message

# ── §3: the settings every project states, in both configurations ─────────────────────────────

REQUIRED_PROPERTIES = {
  "PlatformToolset": "v145",
  "CharacterSet": "Unicode",
}

REQUIRED_COMPILE_SETTINGS = {
  "LanguageStandard": "stdcpplatest",
  "ConformanceMode": "true",
  "WarningLevel": "Level4",
  "TreatWarningAsError": "true",
  "FloatingPointModel": "Precise",
}

# R16 states the instruction set, and each platform has its own: /arch:AVX2 on x64 (R16) and
# /arch:armv8.7 on ARM64 (ADR-041). These are the names MSBuild gives the two switches.
INSTRUCTION_SET = "EnableEnhancedInstructionSet"
REQUIRED_INSTRUCTION_SET = {"x64": "AdvancedVectorExtensions2", "ARM64": "CPUExtensionRequirementsARMv87"}

# ADR-003: the whole of what x64 and ARM64 may disagree on.
MAY_DIFFER_BY_PLATFORM = {INSTRUCTION_SET}

NOT_SOURCE_DIRECTORIES = ProjectModel.NOT_SOURCE_DIRECTORIES

# R14: a package is restored into packages/ beside the solution and imported from there.
_PACKAGE_IMPORT = re.compile(r"^\.\.[\\/](?:\.\.[\\/])*packages[\\/]([^\\/]+)[\\/]")
ADR_DIRECTORY = "Design/ADR/"
RESTORED_PACKAGES_DIRECTORY = "packages"  # at the root only: restored by NuGet, never committed

# AGENTS.md §3: "that list is the whole of what may differ". PreprocessorDefinitions is handled
# apart, because it may differ in exactly one token: _DEBUG against NDEBUG.
MAY_DIFFER = {
  "Optimization",
  "FunctionLevelLinking",
  "IntrinsicFunctions",
  "UseDebugLibraries",
  "RuntimeLibrary",
  "LinkIncremental",
  "WholeProgramOptimization",
  "EnableCOMDATFolding",
  "OptimizeReferences",
  "LinkTimeCodeGeneration",
}

# The three settings a single file could use to step around the project's own.
OVERRIDABLE_COMPILE_SETTINGS = {"AdditionalIncludeDirectories", "DisableSpecificWarnings", "AdditionalOptions"}

# Switches that would undo a required setting from inside AdditionalOptions.
_FORBIDDEN_OPTION = re.compile(r"(?:^|\s)[/-](?:w\b|W[0-3]\b|wd\d+|WX-|permissive(?!-)|std:|fp:|arch:)\S*")

# ── §1 R7 and §2: names and places ────────────────────────────────────────────────────────────

SOURCE_EXTENSIONS = {".h": "ClInclude", ".cpp": "ClCompile"}
SHADER_EXTENSION = ".hlsl"
UNUSED_EXTENSIONS = {".hpp", ".hh", ".hxx", ".cc", ".cxx", ".inl", ".ipp", ".tpp"}
WIZARD_FILE_NAMES = {"pch.h", "pch.cpp", "framework.h", "targetver.h", "Resource.h"}
SANCTIONED_SUBDIRECTORIES = {"Shader", "CompiledShader"}
# Build output: skipped by every check but the tracked-output one.
GENERATED_SUBDIRECTORIES = ProjectModel.GENERATED_SUBDIRECTORIES
BUILD_OUTPUT_DIRECTORIES = {"x64", ".vs", "AppPackages", *GENERATED_SUBDIRECTORIES}

# A packaged application's logos: Package.appxmanifest names them as Assets\<Logo>.png, so the
# folder is the packaging tools' and not ours to flatten. It holds images and nothing else -- a
# header in there would be linted by nothing, exactly as in any other subdirectory.
PACKAGE_ASSET_SUBDIRECTORY = "Assets"
PACKAGE_ASSET_EXTENSIONS = {".png", ".jpg"}
# What the game loads when it runs travels in the package beside the logos, one folder for each kind
# and nothing but that kind in it: the application's project lists each file as deployed content.
PACKAGE_CONTENT_SUBDIRECTORIES = {
  "Models": {".cmo"},
  "Sites": {".cmo"},
  "Effects": {".dds"},
  "Hud": {".dds"},
  "Sounds": {".wav", ".json"},
  "Landscape": {".ground", ".places"},
}

# ADR-052: a model is made in Design/Art, and the game's copy of it is the same file. The build of
# the application copies it (the target SyncModels) and this check fails a copy left behind.
ART_DIRECTORY = "Design/Art/"
MODEL_EXTENSION = ".cmo"
# Two different models under one name, until one of them is chosen. VectorDawn.vcxproj leaves the
# same file out of SyncModels: a name taken out here is taken out there.
HELD_BACK_MODELS = {"soldier.cmo"}

_PASCAL_CASE = re.compile(r"^[A-Z][A-Za-z0-9]*$")
_SHADER_NAME = re.compile(r"^[A-Z][A-Za-z0-9]*(VS|PS)\.hlsl$")
SHADER_TYPES = {"VS": "Vertex", "PS": "Pixel"}
SHADER_MODEL = "6.7"  # ADR-044

# Filters that group by what kind of file something is. The first three are the Visual Studio
# defaults that AGENTS.md §2 says are deleted when a project is created and never come back.
FILTERS_BY_KIND = {
  "source files",
  "header files",
  "resource files",
  "sources",
  "headers",
  "source",
  "header",
  "include",
  "includes",
  "src",
  "cpp",
  "h",
}

# ── §1 R2: affixes ────────────────────────────────────────────────────────────────────────────

_TYPE_DECLARATION = re.compile(
  r"\b(?:class|struct|union|enum(?:\s+(?:class|struct))?|concept)\s+"
  r"(?:\[\[[^\]]*\]\]\s*|alignas\s*\([^)]*\)\s*)*([A-Za-z_]\w*)"
)
_TYPE_ALIAS = re.compile(r"\busing\s+([A-Za-z_]\w*)\s*(?:\[\[[^\]]*\]\]\s*)?=")
_TYPEDEF = re.compile(r"\btypedef\b[^;{}()]*?\b([A-Za-z_]\w*)\s*;")
_KEYWORDS_AFTER_TYPE_KEYWORD = {"class", "struct", "final", "typename", "const", "volatile"}

_BANNED_SUFFIX = re.compile(r"(Base|Abstract|Impl|_t)$")
_BANNED_WORD_PREFIX = re.compile(r"^(Base|Abstract)(?=[A-Z])")
_BANNED_LETTER_PREFIX = re.compile(r"^([CSEI])(?=[A-Z][a-z])")

# SDK interfaces a header may forward-declare. They keep the SDK's spelling (R4), and the letter
# rule above would otherwise read their `I` as ours. `ID3D12Device` and its relatives need no
# entry: the letter after the prefix is not followed by a lower-case one.
SDK_TYPE_NAMES = {"IUnknown", "IDispatch", "IInspectable", "IStream"}

# ── §1 R11: spelling families ─────────────────────────────────────────────────────────────────
#
# Checked per WORD of an identifier, after splitting on case and underscores, so that
# `m_baseColour`, `NormaliseVector` and `GREY_LEVEL` are all seen. Prose is not checked: comments
# and string literals are blanked out before the identifiers are read.

# A word that STARTS with the left-hand side is reported; the right-hand side replaces it.
SPELLING_STEMS = {
  "colour": "color",
  "behaviour": "behavior",
  "neighbour": "neighbor",
  "flavour": "flavor",
  "harbour": "harbor",
  "armour": "armor",
  "honour": "honor",
  "favour": "favor",
  "labour": "labor",
  "rumour": "rumor",
  "vapour": "vapor",
  "odour": "odor",
  "humour": "humor",
  "vigour": "vigor",
  "valour": "valor",
  "endeavour": "endeavor",
  "centre": "center",
  "centring": "centering",
  "fibre": "fiber",
  "calibre": "caliber",
  "theatre": "theater",
  "spectre": "specter",
  "sabre": "saber",
  "lustre": "luster",
  "manoeuvre": "maneuver",
  "manoeuvring": "maneuvering",
  "manoeuvrab": "maneuverab",
  "grey": "gray",
  "defence": "defense",
  "offence": "offense",
  "licence": "license",
  "pretence": "pretense",
  "artefact": "artifact",
  "jewellery": "jewelry",
  "aluminium": "aluminum",
  "plough": "plow",
  "mould": "mold",
  "smoulder": "smolder",
  "judgement": "judgment",
  "sceptic": "skeptic",
  "cancelled": "canceled",
  "cancelling": "canceling",
  "travelled": "traveled",
  "travelling": "traveling",
  "traveller": "traveler",
  "modelled": "modeled",
  "modelling": "modeling",
  "labelled": "labeled",
  "labelling": "labeling",
  "levelled": "leveled",
  "levelling": "leveling",
  "signalled": "signaled",
  "signalling": "signaling",
  "fuelled": "fueled",
  "fuelling": "fueling",
  "tunnelled": "tunneled",
  "tunnelling": "tunneling",
  "channelled": "channeled",
  "channelling": "channeling",
  "marshalled": "marshaled",
  "marshalling": "marshaling",
}

# A word that CONTAINS the left-hand side is reported: kilometre, millilitre.
SPELLING_INFIXES = {
  "metre": "meter",
  "litre": "liter",
}

# Reported only as a whole word, because a longer word starting the same way is not British:
# `analyses` is the plural of `analysis`, and `programmer` is nobody's `programme`.
SPELLING_WORDS = {
  "analyse": "analyze",
  "analysed": "analyzed",
  "analyser": "analyzer",
  "analysers": "analyzers",
  "analysing": "analyzing",
  "paralyse": "paralyze",
  "paralysed": "paralyzed",
  "catalyse": "catalyze",
  "catalysed": "catalyzed",
  "programme": "program",
  "programmes": "programs",
  "tyre": "tire",
  "tyres": "tires",
  "fulfil": "fulfill",
  "fulfils": "fulfills",
  "fulfilment": "fulfillment",
  "skilful": "skillful",
  "ageing": "aging",
  "speciality": "specialty",
}

# The -ise family. A word is reported when it is one of these stems plus one of the endings below,
# so `emphasis`, `synthesis` and `Polaris` pass and `emphasise`, `synthesised` and `polarising` do not.
_ISE_STEMS = """
  initialis reinitialis deinitialis uninitialis serialis deserialis normalis denormalis renormalis
  unnormalis orthonormalis quantis dequantis synchronis desynchronis resynchronis optimis organis
  reorganis realis recognis finalis minimis maximis customis visualis summaris prioritis authoris
  unauthoris tokenis randomis utilis localis equalis stabilis destabilis parallelis rasteris vectoris
  memois sanitis linearis discretis digitis standardis specialis generalis materialis dematerialis
  categoris emphasis anonymis capitalis centralis decentralis characteris externalis internalis
  factoris formalis harmonis itemis memoris mobilis immobilis modularis neutralis parametris
  parameteris penalis polaris depolaris regularis symbolis synthesis virtualis voxelis weaponis
  criticis energis idealis magnetis demagnetis theoris vaporis victimis apologis colonis hypothesis
  jeopardis legalis modernis monetis popularis scrutinis sensitis desensitis socialis vandalis
  pixelis canonicalis diagonalis orthogonalis globalis atomis alphabetis amortis containeris
  contextualis incentivis miniaturis personalis rationalis stylis trivialis unitis
""".split()
_ISE_WORD = re.compile(rf"^({'|'.join(_ISE_STEMS)})(e|ed|es|er|ers|ing|ation|ations|able)$")

_IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
_WORD = re.compile(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+")


# ── Reading source text ───────────────────────────────────────────────────────────────────────


def _blank(text: str) -> str:
  return "".join(character if character == "\n" else " " for character in text)


def code_only(text: str) -> str:
  """The text with comments and literals blanked out. Offsets and line numbers are unchanged."""
  out: list[str] = []
  index = 0
  length = len(text)
  while index < length:
    character = text[index]
    following = text[index + 1] if index + 1 < length else ""

    if character == "/" and following == "/":
      end = text.find("\n", index)
      end = length if end < 0 else end
    elif character == "/" and following == "*":
      end = text.find("*/", index + 2)
      end = length if end < 0 else end + 2
    elif character == '"' and index > 0 and text[index - 1] == "R" and "(" in text[index : index + 20]:
      # R"delimiter( ... )delimiter"
      delimiter = text[index + 1 : text.index("(", index)]
      end = text.find(")" + delimiter + '"', index)
      end = length if end < 0 else end + len(delimiter) + 2
    elif character == '"':
      end = _end_of_literal(text, index, '"')
    elif character == "'":
      before = text[index - 1] if index > 0 else ""
      if before.isalnum() and following.isalnum():  # a digit separator: 1'000'000
        out.append(character)
        index += 1
        continue
      end = _end_of_literal(text, index, "'")
    else:
      out.append(character)
      index += 1
      continue

    out.append(_blank(text[index:end]))
    index = end
  return "".join(out)


def _end_of_literal(text: str, start: int, quote: str) -> int:
  index = start + 1
  while index < len(text):
    character = text[index]
    if character == "\\":
      index += 2
      continue
    if character == quote:
      return index + 1
    if character == "\n":
      return index
    index += 1
  return len(text)


def _line_of(text: str, offset: int) -> int:
  return text.count("\n", 0, offset) + 1


def _read(root: Path, relative: str) -> str:
  return (root / relative).read_text(encoding="utf-8-sig", errors="replace")


# ── §1 R11 ────────────────────────────────────────────────────────────────────────────────────


def american_spelling(word: str) -> str | None:
  """The spelling R11 wants for one lower-case word, or None when the word is already fine."""
  if word in SPELLING_WORDS:
    return SPELLING_WORDS[word]
  for british, american in SPELLING_STEMS.items():
    if word.startswith(british):
      rest = word[len(british) :]
      # centre -> center, and so centred -> centered, not "centerd".
      return american + ("ed" if british.endswith("re") and rest == "d" else rest)
  for british, american in SPELLING_INFIXES.items():
    if british in word:
      return word.replace(british, american)
  match = _ISE_WORD.match(word)
  if match:
    return match.group(1)[:-1] + "z" + match.group(2)
  return None


def _spelling_of_identifier(identifier: str) -> tuple[str, str] | None:
  """The first word of an identifier that R11 rejects, and what to write, in the word's own case."""
  for word in _WORD.findall(identifier):
    american = american_spelling(word.lower())
    if american:
      if word.isupper():
        return word, american.upper()
      return word, american.capitalize() if word[0].isupper() else american
  return None


def check_spelling_in_source(relative: str, code: str) -> list[Finding]:
  findings: list[Finding] = []
  reported: set[str] = set()
  for match in _IDENTIFIER.finditer(code):
    identifier = match.group(0)
    if identifier in reported:
      continue
    spelling = _spelling_of_identifier(identifier)
    if spelling:
      reported.add(identifier)
      findings.append(
        (
          relative,
          _line_of(code, match.start()),
          "R11",
          f"'{identifier}' spells '{spelling[0]}'; write '{spelling[1]}'",
        )
      )
  return findings


def check_spelling_of_name(relative: str, name: str, what: str) -> list[Finding]:
  spelling = _spelling_of_identifier(name)
  if spelling:
    return [(relative, 0, "R11", f"{what} '{name}' spells '{spelling[0]}'; write '{spelling[1]}'")]
  return []


# ── §1 R2 ─────────────────────────────────────────────────────────────────────────────────────


def _declared_type_names(code: str) -> list[tuple[int, str]]:
  names: list[tuple[int, str]] = []
  for match in _TYPE_DECLARATION.finditer(code):
    name = match.group(1)
    if name in _KEYWORDS_AFTER_TYPE_KEYWORD:
      continue
    # `template <class T, class U>` declares parameters, not types (R5 covers those).
    before = code[: match.start()].rstrip()
    if before.endswith(("<", ",")):
      continue
    names.append((match.start(1), name))
  for pattern in (_TYPE_ALIAS, _TYPEDEF):
    names.extend((match.start(1), match.group(1)) for match in pattern.finditer(code))
  return names


def check_type_affixes(relative: str, code: str) -> list[Finding]:
  findings: list[Finding] = []
  seen: set[tuple[int, str]] = set()
  for offset, name in _declared_type_names(code):
    line = _line_of(code, offset)
    if (line, name) in seen or name in SDK_TYPE_NAMES:
      continue
    seen.add((line, name))
    for pattern, kind in (
      (_BANNED_SUFFIX, "suffix"),
      (_BANNED_WORD_PREFIX, "prefix"),
      (_BANNED_LETTER_PREFIX, "prefix"),
    ):
      match = pattern.search(name)
      if match:
        findings.append(
          (relative, line, "R2", f"type '{name}' carries the {kind} '{match.group(1)}'; name the concept")
        )
        break
  return findings


# ── §3: one project's build shape ─────────────────────────────────────────────────────────────


def _same(value: str | None, expected: str) -> bool:
  return value is not None and value.strip().lower() == expected.lower()


def _definitions(value: str) -> list[str]:
  return [part.strip() for part in value.split(";") if part.strip()]


def _drift(left: dict[str, str], right: dict[str, str], names: tuple[str, str], may_differ: set[str]) -> list[str]:
  """Everything two builds disagree on that AGENTS.md §3 does not list as allowed to differ."""
  messages: list[str] = []
  by_configuration = names == CONFIGURATIONS
  for name in sorted(set(left) | set(right)):
    if name in may_differ or left.get(name) == right.get(name):
      continue
    if name == "PreprocessorDefinitions" and by_configuration:
      left_only = set(_definitions(left.get(name, ""))) - set(_definitions(right.get(name, "")))
      right_only = set(_definitions(right.get(name, ""))) - set(_definitions(left.get(name, "")))
      if left_only == {"_DEBUG"} and right_only == {"NDEBUG"}:
        continue
      messages.append(
        "PreprocessorDefinitions may differ only by _DEBUG against NDEBUG; "
        f"Debug alone has {sorted(left_only)}, Release alone has {sorted(right_only)}"
      )
    else:
      messages.append(
        f"{name} is {_shown(left.get(name))} in {names[0]} and {_shown(right.get(name))} in {names[1]}; "
        "it is not on the list of settings that may differ"
      )
  return messages


def _shown(value: str | None) -> str:
  return "not set" if value is None else f"'{value}'"


class _Report:
  """Findings on one project, said once when every build of a kind has them.

  A setting missing from all four builds is one mistake, made in the one place both platforms
  share, and reading it four times hides the finding beside it. So a message is collected per
  build and then labelled with as much as it takes to say where it holds: nothing, `Debug`,
  `ARM64`, or `Debug|ARM64`.
  """

  def __init__(self, path: str) -> None:
    self.path = path
    self.plain: list[tuple[str, str]] = []  # rule, message
    self.scoped: dict[tuple[str, str], set[str]] = {}  # (rule, message) -> builds

  def add(self, message: str, rule: str = "§3") -> None:
    self.plain.append((rule, message))

  def add_for(self, builds: list[str], message: str, rule: str = "§3") -> None:
    self.scoped.setdefault((rule, message), set()).update(builds)

  @staticmethod
  def _labels(builds: set[str]) -> list[str]:
    if builds == set(BUILDS):
      return [""]
    labels: list[str] = []
    rest = set(builds)
    for configuration in CONFIGURATIONS:
      whole = {build_of(configuration, platform) for platform in PLATFORMS}
      if whole <= rest:
        labels.append(configuration)
        rest -= whole
    for platform in PLATFORMS:
      whole = {build_of(configuration, platform) for configuration in CONFIGURATIONS}
      if whole <= rest:
        labels.append(platform)
        rest -= whole
    return labels + [build for build in BUILDS if build in rest]

  def findings(self) -> list[Finding]:
    found = [(self.path, 0, rule, message) for rule, message in self.plain]
    for (rule, message), builds in self.scoped.items():
      found += [(self.path, 0, rule, f"{label}: {message}" if label else message) for label in self._labels(builds)]
    return found


def check_build_shape(project: Project, project_names: set[str], packages: set[str] | None = None) -> list[Finding]:
  """packages: the <id>.<version> names in the project's packages.config, or None when it has none."""
  report = _Report(project.path)

  if set(project.configurations) != set(BUILDS) or len(project.configurations) != len(BUILDS):
    report.add(f"configurations are {sorted(project.configurations)}; exactly {sorted(BUILDS)} are allowed")
  for platform in sorted(project.condition_platforms - set(PLATFORMS)):
    report.add(f"a condition names the platform '{platform}'; {' and '.join(PLATFORMS)} are the only platforms")
  for condition in project.unreadable:
    report.add(
      f"cannot read the condition \"{condition}\"; use '$(Configuration)|$(Platform)'=='<Configuration>|<Platform>' "
      "or one of its two halves"
    )
  for imported in project.imports:
    if imported.startswith(("$(VCTargetsPath)", "$(UserRootDir)")):
      continue
    package = _PACKAGE_IMPORT.match(imported)
    if package and package.group(1) in (packages or set()):
      continue
    if package:
      report.add(f"imports the package '{package.group(1)}', which its packages.config does not list", "R14")
    else:
      report.add(
        f"imports '{imported}'; this checker does not follow repository imports, so state the setting in the "
        "project file, or teach the checker to read the import in the change that adds it"
      )

  for build in BUILDS:
    platform = build.split("|")[1]
    properties = project.properties[build]
    for name, value in REQUIRED_PROPERTIES.items():
      if not _same(properties.get(name), value):
        report.add_for([build], f"{name} is {_shown(properties.get(name))}; it must be '{value}'")
    out_directory = properties.get("OutDir")
    if out_directory is not None and not out_directory.startswith("$(SolutionDir)"):
      report.add_for([build], f"OutDir is '{out_directory}'; output paths are anchored on $(SolutionDir)")

    compile_defaults = project.definitions[build].get("ClCompile", {})
    for name, value in REQUIRED_COMPILE_SETTINGS.items():
      if not _same(compile_defaults.get(name), value):
        report.add_for([build], f"ClCompile {name} is {_shown(compile_defaults.get(name))}; it must be '{value}'")
    instruction_set = REQUIRED_INSTRUCTION_SET[platform]
    stated = compile_defaults.get(INSTRUCTION_SET)
    if not _same(stated, instruction_set):
      report.add_for([build], f"ClCompile {INSTRUCTION_SET} is {_shown(stated)}; it must be '{instruction_set}'")

    for item in project.items_of("ClCompile"):
      own = item.metadata.get(build, {})
      for name, value in REQUIRED_COMPILE_SETTINGS.items():
        if name in own and not _same(own[name], value):
          report.add_for([build], f"{item.path} overrides {name} with '{own[name]}'; it must be '{value}'")
      if INSTRUCTION_SET in own:
        report.add_for([build], f"{item.path} overrides {INSTRUCTION_SET}; the project states it, once")

    for message in _check_compile_settings(project, "ClCompile", compile_defaults, project_names):
      report.add_for([build], message)
    for item in project.items_of("ClCompile"):
      if OVERRIDABLE_COMPILE_SETTINGS.intersection(item.metadata.get(build, {})):
        settings = project.effective(item, build)
        for message in _check_compile_settings(project, item.path, settings, project_names):
          report.add_for([build], message)

  # Debug against Release on each platform, then x64 against ARM64 in each configuration.
  pairs = [
    ([build_of(name, platform) for name in CONFIGURATIONS], CONFIGURATIONS, MAY_DIFFER) for platform in PLATFORMS
  ] + [
    ([build_of(configuration, name) for name in PLATFORMS], PLATFORMS, MAY_DIFFER_BY_PLATFORM)
    for configuration in CONFIGURATIONS
  ]
  for builds, names, may_differ in pairs:
    left, right = builds
    for message in _drift(project.properties[left], project.properties[right], names, may_differ):
      report.add_for(builds, f"properties: {message}")
    for tool in sorted(set(project.definitions[left]) | set(project.definitions[right])):
      settings = (project.definitions[left].get(tool, {}), project.definitions[right].get(tool, {}))
      for message in _drift(*settings, names, may_differ):
        report.add_for(builds, f"{tool}: {message}")
    for item in project.items:
      if item.configurations == set(BUILDS):
        for message in _drift(item.metadata.get(left, {}), item.metadata.get(right, {}), names, may_differ):
          report.add_for(builds, f"{item.path}: {message}")

  for item in project.items:
    if item.configurations != set(BUILDS):
      part = ", ".join(_Report._labels(item.configurations)) if item.configurations else "no build"  # noqa: SLF001
      report.add(f"{item.path} is part of {part or 'every build'}; an item is in every build or in none")

  return report.findings()


def _check_compile_settings(
  project: Project, owner: str, settings: dict[str, str], project_names: set[str]
) -> list[str]:
  messages: list[str] = []

  def report(message: str) -> None:
    messages.append(f"{owner}: {message}")

  for entry in _definitions(settings.get("AdditionalIncludeDirectories", "")):
    if entry.startswith("%("):
      continue
    match = re.fullmatch(r"\$\(SolutionDir\)([A-Za-z0-9]+)[\\/]?", entry)
    if match and match.group(1) == project.name:
      report(f"include directory '{entry}' is the project's own; a quoted include already finds it")
    elif match and match.group(1) not in project_names:
      report(f"include directory '{entry}' names no project in this tree")
    elif not match and not entry.startswith(("$(VCInstallDir)", "$(VC_")):
      report(f"include directory '{entry}' must be another project's, spelled $(SolutionDir)<Project>")

  silenced = [part for part in _definitions(settings.get("DisableSpecificWarnings", "")) if not part.startswith("%(")]
  if silenced:
    report(f"DisableSpecificWarnings silences {silenced}; fix the cause or report it")
  option = _FORBIDDEN_OPTION.search(settings.get("AdditionalOptions", ""))
  if option:
    report(f"AdditionalOptions carries '{option.group(0).strip()}', which overrides a required setting")
  return messages


def check_shaders(project: Project) -> list[Finding]:
  report = _Report(project.path)
  for item in project.items_of("FXCompile"):
    name = item.path.rsplit("/", 1)[-1]
    match = _SHADER_NAME.match(name)
    if not match:
      continue  # reported with the file names
    stem = name[: -len(SHADER_EXTENSION)]
    stage = match.group(1)
    for build in sorted(item.configurations):
      settings = project.effective(item, build)
      problems: list[str] = []
      if not _same(settings.get("ShaderType"), SHADER_TYPES[stage]):
        problems.append(
          f"ShaderType is {_shown(settings.get('ShaderType'))}; a {stage} file is '{SHADER_TYPES[stage]}'"
        )
      if settings.get("ShaderModel") != SHADER_MODEL:
        problems.append(f"ShaderModel is {_shown(settings.get('ShaderModel'))}; it must be '{SHADER_MODEL}'")
      header = settings.get("HeaderFileOutput", "").replace("/", "\\")
      if header.removeprefix("$(ProjectDir)") not in (f"CompiledShader\\{stem}.h", "CompiledShader\\%(Filename).h"):
        problems.append(
          f"HeaderFileOutput is {_shown(settings.get('HeaderFileOutput'))}; it must be CompiledShader\\%(Filename).h"
        )
      if settings.get("VariableName") not in (f"g_{stem}", "g_%(Filename)"):
        problems.append(f"VariableName is {_shown(settings.get('VariableName'))}; it must be g_%(Filename)")
      if settings.get("ObjectFileOutput") != "":
        problems.append(
          "ObjectFileOutput must be stated and empty; shaders are compiled into the executable, with no .cso"
        )
      for problem in problems:
        report.add_for([build], f"{item.path}: {problem}", "§2")
  return report.findings()


# ── §1 R7 and §2: registration, names and places ──────────────────────────────────────────────


def check_registration(project: Project, filters: Filters | None, files_on_disk: set[str]) -> list[Finding]:
  """Every source file is in the .vcxproj and the .filters, and everything they list exists."""
  findings: list[Finding] = []
  prefix = project.directory + "/"
  listed: dict[str, str] = {}

  for item in project.items:
    if item.kind in ("ProjectReference", "ProjectConfiguration"):
      if item.kind == "ProjectReference" and _resolve(prefix, item.path) not in files_on_disk:
        findings.append((project.path, 0, "R7", f"references '{item.include}', which does not exist"))
      continue
    if ".." in item.path.split("/") or "$(" in item.path or "*" in item.path:
      findings.append(
        (project.path, 0, "R7", f"item '{item.include}' reaches outside the project folder or is not a plain path")
      )
      continue
    if item.path in listed:
      findings.append((project.path, 0, "R7", f"'{item.include}' is listed more than once"))
    listed[item.path] = item.kind
    if prefix + item.path not in files_on_disk:
      findings.append((project.path, 0, "R7", f"lists '{item.include}', which is not on disk"))

  wanted_kinds = dict(SOURCE_EXTENSIONS)
  wanted_kinds[SHADER_EXTENSION] = "FXCompile"
  for name in sorted(files_on_disk):
    if not name.startswith(prefix):
      continue
    relative = name[len(prefix) :]
    wanted = wanted_kinds.get(Path(name).suffix)
    if wanted is None or ProjectModel.is_generated(name):
      continue
    if relative not in listed:
      findings.append((name, 0, "R7", f"is not in {project.path}; a file missing from the project is not built"))
    elif listed[relative] != wanted:
      findings.append((name, 0, "R7", f"is a <{listed[relative]}> item in {project.path}; it must be a <{wanted}>"))

  if filters is None:
    findings.append((project.path, 0, "R7", "has no .vcxproj.filters beside it"))
    return findings

  filtered = {path: kind for (kind, path) in filters.items}
  for path, kind in sorted(listed.items()):
    if path not in filtered:
      findings.append((filters.path, 0, "R7", f"does not list '{path}', which {project.path} does"))
    elif filtered[path] != kind:
      findings.append((filters.path, 0, "R7", f"lists '{path}' as <{filtered[path]}>; the project has <{kind}>"))
  for path in sorted(set(filtered) - set(listed)):
    findings.append((filters.path, 0, "R7", f"lists '{path}', which {project.path} does not"))
  return findings


def _resolve(prefix: str, path: str) -> str:
  parts: list[str] = []
  anchored = path.startswith("$(SolutionDir)")
  for part in (path.removeprefix("$(SolutionDir)") if anchored else prefix + path).split("/"):
    if part == "..":
      if parts:
        parts.pop()
    elif part not in ("", "."):
      parts.append(part)
  return "/".join(parts)


def check_filters(filters: Filters) -> list[Finding]:
  findings: list[Finding] = []

  def report(message: str) -> None:
    findings.append((filters.path, 0, "§2", message))

  for name, by_extension in sorted(filters.declared.items()):
    leaf = name.replace("/", "\\").rsplit("\\", 1)[-1]
    if leaf.lower() in FILTERS_BY_KIND:
      report(f"filter '{name}' groups by kind of file; a filter says what the code does")
    if by_extension:
      report(f"filter '{name}' selects files by extension; remove its <Extensions>")
    findings.extend(check_spelling_of_name(filters.path, leaf.replace(" ", ""), "filter"))

  by_path = {path: name for (_, path), name in filters.items.items()}
  for path, name in sorted(by_path.items()):
    if name is not None and name not in filters.declared:
      report(f"'{path}' is in the filter '{name}', which is not declared")
    if path.endswith(".cpp"):
      header = path[: -len(".cpp")] + ".h"
      if header in by_path and by_path[header] != name:
        report(f"'{path}' is in {_shown(name)} and '{header}' in {_shown(by_path[header])}; a .h sits with its .cpp")
  return findings


def _place(name: str, project_directories: set[str]) -> tuple[str | None, list[str]]:
  """The project directory a file is in, and its path below it. (None, the whole path) outside one."""
  parts = name.split("/")
  for depth in (2, 1):  # Tests/<Project>Tests/ before <Project>/
    directory = "/".join(parts[:depth])
    if directory in project_directories and len(parts) > depth:
      return directory, parts[depth:]
  return None, parts


def check_places_and_names(files: list[str], project_directories: set[str]) -> list[Finding]:
  findings: list[Finding] = []
  for name in files:
    suffix = Path(name).suffix
    directory, rest = _place(name, project_directories)
    base = rest[-1]
    if directory is None and rest[0] in NOT_SOURCE_DIRECTORIES:
      continue

    if suffix in UNUSED_EXTENSIONS:
      findings.append(
        (name, 0, "R7", f"'{suffix}' is not used here; C++ is .h and .cpp, and templates live in the header")
      )
      continue

    if directory is not None and len(rest) > 1:
      if rest[0] in GENERATED_SUBDIRECTORIES:
        continue  # build output, at any depth: the tracked-output check is the one that speaks about it
      if rest[0] == PACKAGE_ASSET_SUBDIRECTORY and len(rest) == 2 and suffix in PACKAGE_ASSET_EXTENSIONS:
        continue
      if rest[0] == PACKAGE_ASSET_SUBDIRECTORY and len(rest) == 3 and suffix in PACKAGE_CONTENT_SUBDIRECTORIES.get(rest[1], ()):
        continue
      if rest[0] not in SANCTIONED_SUBDIRECTORIES or len(rest) > 2:
        what = "a header here is linted by nothing" if suffix == ".h" else "a project folder is flat"
        findings.append(
          (
            name,
            0,
            "§2",
            f"is in a subdirectory of {directory}/; {what}. Only Shader/, CompiledShader/ and the package "
            "images and content in Assets/ are sanctioned",
          )
        )
        continue
      if rest[0] == "Shader" and not _SHADER_NAME.match(base):
        findings.append(
          (
            name,
            0,
            "§2",
            "Shader/ holds <Shader>VS.hlsl and <Shader>PS.hlsl only; another stage or an include file needs "
            "its name agreed in AGENTS.md §2 first",
          )
        )
        continue

    if suffix in SOURCE_EXTENSIONS or suffix == SHADER_EXTENSION:
      if directory is None:
        findings.append(
          (name, 0, "§2", "is outside every project folder; source lives directly in its project's folder")
        )
        continue
      if suffix == SHADER_EXTENSION and len(rest) == 1:
        findings.append((name, 0, "§2", f"belongs in {directory}/Shader/"))
      if suffix in SOURCE_EXTENSIONS and base not in WIZARD_FILE_NAMES and not _PASCAL_CASE.match(Path(base).stem):
        findings.append((name, 0, "R7", "file names are PascalCase, after the file's primary type"))
      findings.extend(check_spelling_of_name(name, Path(base).stem, "file name"))
  return findings


def check_tracked_output(tracked: list[str]) -> list[Finding]:
  """Build and IDE output that git tracks. One finding per output folder, not one per file in it."""
  findings: list[Finding] = []
  folders: dict[str, list[str]] = {}
  for name in tracked:
    parts = name.split("/")
    depth = next((index for index, part in enumerate(parts[:-1]) if part in BUILD_OUTPUT_DIRECTORIES), None)
    if depth is None and parts[0] == RESTORED_PACKAGES_DIRECTORY and len(parts) > 1:
      depth = 0
    if depth is not None:
      folders.setdefault("/".join(parts[: depth + 1]) + "/", []).append(name)
    elif name.endswith(".user"):
      findings.append((name, 0, "§2", "is build or IDE output and is tracked; it is never committed"))
  for folder, names in sorted(folders.items()):
    count = f"{len(names)} tracked files, the first of them {names[0]}" if len(names) > 1 else names[0]
    findings.append((folder, 0, "§2", f"is build or IDE output and is tracked ({count}); it is never committed"))
  return findings


def check_header_filter(root: Path, files: list[str], project_names: set[str]) -> list[Finding]:
  """.clang-tidy's HeaderFilterRegex is a project registry: compare it against the projects."""
  if not project_names:
    return []
  if ".clang-tidy" not in files:
    return [(".clang-tidy", 0, "§1", "is missing; clang-tidy has no naming rules to enforce")]
  match = re.search(r"^HeaderFilterRegex:\s*'(.*)'\s*$", _read(root, ".clang-tidy"), re.MULTILINE)
  if not match:
    return [(".clang-tidy", 0, "§1", "has no single-quoted HeaderFilterRegex this checker can read")]
  try:
    expression = re.compile(match.group(1))
  except re.error as error:
    return [(".clang-tidy", 0, "§1", f"HeaderFilterRegex does not compile: {error}")]

  findings: list[Finding] = []
  for name in sorted(project_names):
    if not all(expression.search(f"{name}{separator}Probe.h") for separator in ("/", "\\")):
      findings.append(
        (
          ".clang-tidy",
          0,
          "§1",
          f"HeaderFilterRegex does not match headers of the project '{name}'; they would be linted by nothing",
        )
      )
  group = re.match(r"\(([^()]*)\)", match.group(1))
  for alternative in group.group(1).split("|") if group else []:
    if re.fullmatch(r"[A-Za-z0-9]+", alternative) and alternative not in project_names:
      findings.append((".clang-tidy", 0, "§1", f"HeaderFilterRegex names '{alternative}', which is not a project"))
  return findings


# ── R14: packages ─────────────────────────────────────────────────────────────────────────────


def load_packages(root: Path, project: Project, files_on_disk: set[str]) -> set[str] | None:
  """The <id>.<version> of every package in the project's packages.config, or None without one."""
  path = f"{project.directory}/packages.config"
  if path not in files_on_disk:
    return None
  return {
    f"{package}.{version}"
    for package, version in re.findall(r'<package\s+id="([^"]+)"\s+version="([^"]+)"', _read(root, path))
  }


def check_packages(root: Path, project: Project, packages: set[str] | None, files: list[str]) -> list[Finding]:
  """R14 is a closed list: a package is on it when an ADR names it, and not before."""
  if not packages:
    return []
  path = f"{project.directory}/packages.config"
  records = "\n".join(_read(root, name) for name in files if name.startswith(ADR_DIRECTORY) and name.endswith(".md"))
  imported = {match.group(1) for match in map(_PACKAGE_IMPORT.match, project.imports) if match}
  findings: list[Finding] = []
  for package in sorted(packages):
    identifier = re.sub(r"\.\d+(\.\d+)*$", "", package)
    if identifier not in records:
      findings.append((path, 0, "R14", f"lists the package '{identifier}', which no ADR in {ADR_DIRECTORY} names"))
    if package not in imported:
      findings.append((path, 0, "R14", f"lists '{package}', which {project.path} does not import"))
  return findings


# ── ADR-052: models ───────────────────────────────────────────────────────────────────────────


def check_model_copies(root: Path, files: list[str], project_directories: set[str]) -> list[Finding]:
  """The game's copy of a model against the model of the same name in Design/Art, byte for byte."""
  originals: dict[str, list[str]] = {}
  for name in files:
    if name.startswith(ART_DIRECTORY) and name.endswith(MODEL_EXTENSION):
      originals.setdefault(Path(name).name, []).append(name)

  findings: list[Finding] = []
  copies: dict[str, str] = {}
  for name in files:
    project, rest = _place(name, project_directories)
    if project is None or rest[0] != PACKAGE_ASSET_SUBDIRECTORY or not name.endswith(MODEL_EXTENSION):
      continue
    model = Path(name).name
    if model in copies:
      findings.append((name, 0, "ADR-052", f"has the name of {copies[model]}; the build would update only one of them"))
      continue
    copies[model] = name
    sources = originals.get(model, [])
    if len(sources) > 1:
      findings.append((name, 0, "ADR-052", f"has more than one original: {', '.join(sources)}"))
    elif sources and model not in HELD_BACK_MODELS and (root / name).read_bytes() != (root / sources[0]).read_bytes():
      findings.append(
        (name, 0, "ADR-052", f"differs from {sources[0]}; change the model there and copy it here, or build {project}")
      )
  return findings


# ── The whole tree ────────────────────────────────────────────────────────────────────────────


def check_tree(root: Path) -> tuple[list[Finding], str]:
  files = ProjectModel.list_files(root)
  files_on_disk = set(files)
  findings: list[Finding] = check_tracked_output(ProjectModel.list_tracked_files(root))

  project_paths = [name for name in files if name.endswith(".vcxproj")]
  projects: list[Project] = []
  for path in project_paths:
    stem = Path(path).stem
    is_suite = stem.endswith(TESTS_DIRECTORY)
    wanted = f"{TESTS_DIRECTORY}/{stem}/{stem}.vcxproj" if is_suite else f"{stem}/{stem}.vcxproj"
    if path != wanted:
      where = (
        f"a test project sits at {TESTS_DIRECTORY}/<Project>Tests/<Project>Tests.vcxproj"
        if is_suite
        else "a project file sits at <Project>/<Project>.vcxproj, one level in"
      )
      findings.append((path, 0, "§2", where))
      continue
    if not _PASCAL_CASE.match(stem):
      findings.append((path, 0, "R7", f"project name '{stem}' is not PascalCase"))
    findings.extend(check_spelling_of_name(path, stem, "project name"))
    projects.append(ProjectModel.load_project(root, path))
  project_names = {project.name for project in projects}
  project_directories = {project.directory for project in projects}

  solutions = ProjectModel.find_solutions(files)
  if len(solutions) > 1:
    findings.append((solutions[1], 0, "§3", f"more than one solution at the root: {', '.join(solutions)}"))
  elif not solutions and project_paths:
    findings.append(
      (project_paths[0], 0, "§3", "there are projects and no solution at the root; builds go through the solution")
    )
  for solution_path in solutions[:1]:
    solution = ProjectModel.load_solution(root, solution_path)
    for platform in sorted(solution.platforms - set(PLATFORMS)):
      findings.append(
        (solution_path, 0, "§3", f"names the platform '{platform}'; {' and '.join(PLATFORMS)} are the only platforms")
      )
    for platform in sorted(set(PLATFORMS) - solution.platforms):
      findings.append(
        (solution_path, 0, "§3", f"does not declare the {platform} platform; state it rather than inherit a default")
      )
    for build_type in sorted(solution.build_types - set(CONFIGURATIONS)):
      findings.append(
        (solution_path, 0, "§3", f"names the configuration '{build_type}'; Debug and Release are the only two")
      )
    for path in sorted(set(project_paths) - set(solution.projects)):
      findings.append((path, 0, "§3", f"is not in {solution_path}; a project outside the solution is built by nothing"))
    for path in sorted(set(solution.projects) - files_on_disk):
      findings.append((solution_path, 0, "§3", f"lists '{path}', which does not exist"))

  findings.extend(check_places_and_names(files, project_directories))
  findings.extend(check_header_filter(root, files, project_names))
  findings.extend(check_model_copies(root, files, project_directories))

  sources = 0
  for project in projects:
    filters_path = project.path + ".filters"
    filters = ProjectModel.load_filters(root, filters_path) if filters_path in files_on_disk else None
    packages = load_packages(root, project, files_on_disk)
    findings.extend(check_build_shape(project, project_names, packages))
    findings.extend(check_packages(root, project, packages, files))
    findings.extend(check_shaders(project))
    findings.extend(check_registration(project, filters, files_on_disk))
    if filters is not None:
      findings.extend(check_filters(filters))

  for name in files:
    suffix = Path(name).suffix
    if _place(name, project_directories)[0] is None or suffix not in (*SOURCE_EXTENSIONS, SHADER_EXTENSION):
      continue
    if ProjectModel.is_generated(name):
      continue
    sources += 1
    code = code_only(_read(root, name))
    findings.extend(check_spelling_in_source(name, code))
    if suffix in SOURCE_EXTENSIONS:
      findings.extend(check_type_affixes(name, code))

  summary = f"{len(solutions)} solution(s), {len(projects)} project(s), {sources} source file(s)"
  return sorted(set(findings)), summary


def main(arguments: list[str] | None = None) -> int:
  parser = argparse.ArgumentParser(description="Check the build shape and the project registries (AGENTS.md §1-§3).")
  parser.add_argument(
    "--root", type=Path, default=ProjectModel.REPO_ROOT, help="the tree to check (default: this repository)"
  )
  options = parser.parse_args(arguments)

  for stream in (sys.stdout, sys.stderr):
    if hasattr(stream, "reconfigure"):
      stream.reconfigure(encoding="utf-8", errors="replace")

  try:
    findings, summary = check_tree(options.root.resolve())
  except ProjectModel.ModelError as error:
    print(f"CheckProjectFiles: {error}", file=sys.stderr)
    return 2

  for path, line, rule, message in findings:
    location = f"{path}:{line}" if line else path
    print(f"{location}: [{rule}] {message}")
  print(f"CheckProjectFiles: {summary}, {len(findings)} finding(s).")
  return 1 if findings else 0


if __name__ == "__main__":
  sys.exit(main())
