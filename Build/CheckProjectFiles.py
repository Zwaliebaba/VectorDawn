#!/usr/bin/env python3
"""Check the build shape and the project registries.

The rules are AGENTS.md's; this script is where the ones no compiler and no linter can see get run:

  §1 R2    a type name carries no prefix and no affix
  §1 R7    file names, and every source file registered in its .vcxproj and its .filters
  §1 R11   one spelling per family in identifiers and file names
  §2       flat project directories, shader names, functional filters, no tracked build output
  §3       x64 only, the compiler settings, and Debug and Release agreeing on everything that is
           not about optimisation -- the static check that stands in for the Release build CI
           does not run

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
from ProjectModel import CONFIGURATIONS, PLATFORM, Filters, Project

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
  "EnableEnhancedInstructionSet": "AdvancedVectorExtensions2",
}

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
BUILD_OUTPUT_DIRECTORIES = {"x64", ".vs", *GENERATED_SUBDIRECTORIES}

# A packaged application's logos: Package.appxmanifest names them as Assets\<Logo>.png, so the
# folder is the packaging tools' and not ours to flatten. It holds images and nothing else -- a
# header in there would be linted by nothing, exactly as in any other subdirectory.
PACKAGE_ASSET_SUBDIRECTORY = "Assets"
PACKAGE_ASSET_EXTENSIONS = {".png", ".jpg"}

_PASCAL_CASE = re.compile(r"^[A-Z][A-Za-z0-9]*$")
_SHADER_NAME = re.compile(r"^[A-Z][A-Za-z0-9]*(VS|PS)\.hlsl$")
SHADER_TYPES = {"VS": "Vertex", "PS": "Pixel"}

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


def _drift(path: str, where: str, debug: dict[str, str], release: dict[str, str]) -> list[Finding]:
  """Everything Debug and Release disagree on that AGENTS.md §3 does not list as allowed to differ."""
  findings: list[Finding] = []
  for name in sorted(set(debug) | set(release)):
    if name in MAY_DIFFER or debug.get(name) == release.get(name):
      continue
    if name == "PreprocessorDefinitions":
      debug_only = set(_definitions(debug.get(name, ""))) - set(_definitions(release.get(name, "")))
      release_only = set(_definitions(release.get(name, ""))) - set(_definitions(debug.get(name, "")))
      if debug_only == {"_DEBUG"} and release_only == {"NDEBUG"}:
        continue
      message = (
        f"{where}: PreprocessorDefinitions may differ only by _DEBUG against NDEBUG; "
        f"Debug alone has {sorted(debug_only)}, Release alone has {sorted(release_only)}"
      )
    else:
      message = (
        f"{where}: {name} is {_shown(debug.get(name))} in Debug and {_shown(release.get(name))} in Release; "
        "it is not on the list of settings that may differ"
      )
    findings.append((path, 0, "§3", message))
  return findings


def _shown(value: str | None) -> str:
  return "not set" if value is None else f"'{value}'"


def check_build_shape(project: Project, project_names: set[str]) -> list[Finding]:
  findings: list[Finding] = []

  def report(message: str, rule: str = "§3") -> None:
    findings.append((project.path, 0, rule, message))

  expected = {f"{configuration}|{PLATFORM}" for configuration in CONFIGURATIONS}
  if set(project.configurations) != expected or len(project.configurations) != len(expected):
    report(f"configurations are {sorted(project.configurations)}; exactly {sorted(expected)} are allowed")
  for platform in sorted(project.condition_platforms - {PLATFORM}):
    report(f"a condition names the platform '{platform}'; x64 is the only platform")
  for condition in project.unreadable:
    report(f"cannot read the condition \"{condition}\"; use '$(Configuration)|$(Platform)'=='<Configuration>|x64'")
  for imported in project.imports:
    if not imported.startswith(("$(VCTargetsPath)", "$(UserRootDir)")):
      report(
        f"imports '{imported}'; this checker does not follow repository imports, so state the setting in the "
        "project file, or teach the checker to read the import in the change that adds it"
      )

  for configuration in CONFIGURATIONS:
    properties = project.properties[configuration]
    for name, value in REQUIRED_PROPERTIES.items():
      if not _same(properties.get(name), value):
        report(f"{configuration}: {name} is {_shown(properties.get(name))}; it must be '{value}'")
    out_directory = properties.get("OutDir")
    if out_directory is not None and not out_directory.startswith("$(SolutionDir)"):
      report(f"{configuration}: OutDir is '{out_directory}'; output paths are anchored on $(SolutionDir)")

    compile_defaults = project.definitions[configuration].get("ClCompile", {})
    for name, value in REQUIRED_COMPILE_SETTINGS.items():
      if not _same(compile_defaults.get(name), value):
        report(f"{configuration}: ClCompile {name} is {_shown(compile_defaults.get(name))}; it must be '{value}'")

    for item in project.items_of("ClCompile"):
      own = item.metadata.get(configuration, {})
      for name, value in REQUIRED_COMPILE_SETTINGS.items():
        if name in own and not _same(own[name], value):
          report(f"{configuration}: {item.path} overrides {name} with '{own[name]}'; it must be '{value}'")

    findings.extend(_check_compile_settings(project, configuration, "ClCompile", compile_defaults, project_names))
    for item in project.items_of("ClCompile"):
      if OVERRIDABLE_COMPILE_SETTINGS.intersection(item.metadata.get(configuration, {})):
        settings = project.effective(item, configuration)
        findings.extend(_check_compile_settings(project, configuration, item.path, settings, project_names))

  findings.extend(_drift(project.path, "properties", project.properties["Debug"], project.properties["Release"]))
  tools = set(project.definitions["Debug"]) | set(project.definitions["Release"])
  for tool in sorted(tools):
    debug = project.definitions["Debug"].get(tool, {})
    release = project.definitions["Release"].get(tool, {})
    findings.extend(_drift(project.path, tool, debug, release))
  for item in project.items:
    if item.configurations != set(CONFIGURATIONS):
      report(
        f"{item.path} is part of {sorted(item.configurations) or 'no configuration'}; an item is in both or in neither"
      )
      continue
    findings.extend(_drift(project.path, item.path, item.metadata.get("Debug", {}), item.metadata.get("Release", {})))

  return findings


def _check_compile_settings(
  project: Project, configuration: str, owner: str, settings: dict[str, str], project_names: set[str]
) -> list[Finding]:
  findings: list[Finding] = []

  def report(message: str) -> None:
    findings.append((project.path, 0, "§3", f"{configuration}: {owner}: {message}"))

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
  return findings


def check_shaders(project: Project) -> list[Finding]:
  findings: list[Finding] = []
  for item in project.items_of("FXCompile"):
    name = item.path.rsplit("/", 1)[-1]
    match = _SHADER_NAME.match(name)
    if not match:
      continue  # reported with the file names
    stem = name[: -len(SHADER_EXTENSION)]
    stage = match.group(1)
    for configuration in sorted(item.configurations):
      settings = project.effective(item, configuration)
      problems: list[str] = []
      if not _same(settings.get("ShaderType"), SHADER_TYPES[stage]):
        problems.append(
          f"ShaderType is {_shown(settings.get('ShaderType'))}; a {stage} file is '{SHADER_TYPES[stage]}'"
        )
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
        findings.append((project.path, 0, "§2", f"{configuration}: {item.path}: {problem}"))
  return findings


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


def check_places_and_names(files: list[str], project_directories: set[str]) -> list[Finding]:
  findings: list[Finding] = []
  for name in files:
    parts = name.split("/")
    suffix = Path(name).suffix
    base = parts[-1]
    in_project = parts[0] in project_directories and len(parts) > 1

    if suffix in UNUSED_EXTENSIONS:
      findings.append(
        (name, 0, "R7", f"'{suffix}' is not used here; C++ is .h and .cpp, and templates live in the header")
      )
      continue

    if in_project and len(parts) > 2:
      if parts[1] in GENERATED_SUBDIRECTORIES:
        continue  # build output, at any depth: the tracked-output check is the one that speaks about it
      if parts[1] == PACKAGE_ASSET_SUBDIRECTORY and len(parts) == 3 and suffix in PACKAGE_ASSET_EXTENSIONS:
        continue
      if parts[1] not in SANCTIONED_SUBDIRECTORIES or len(parts) > 3:
        what = "a header here is linted by nothing" if suffix == ".h" else "a project folder is flat"
        findings.append(
          (
            name,
            0,
            "§2",
            f"is in a subdirectory of {parts[0]}/; {what}. Only Shader/, CompiledShader/ and the package "
            "images in Assets/ are sanctioned",
          )
        )
        continue
      if parts[1] == "Shader" and not _SHADER_NAME.match(base):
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
      if not in_project:
        findings.append(
          (name, 0, "§2", "is outside every project folder; source lives directly in its project's folder")
        )
        continue
      if suffix == SHADER_EXTENSION and len(parts) == 2:
        findings.append((name, 0, "§2", f"belongs in {parts[0]}/Shader/"))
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


# ── The whole tree ────────────────────────────────────────────────────────────────────────────


def check_tree(root: Path) -> tuple[list[Finding], str]:
  files = ProjectModel.list_files(root)
  files_on_disk = set(files)
  findings: list[Finding] = check_tracked_output(ProjectModel.list_tracked_files(root))

  project_paths = [name for name in files if name.endswith(".vcxproj")]
  projects: list[Project] = []
  for path in project_paths:
    parts = path.split("/")
    if len(parts) != 2 or parts[0] != Path(path).stem:
      findings.append((path, 0, "§2", "a project file sits at <Project>/<Project>.vcxproj, one level in"))
      continue
    if not _PASCAL_CASE.match(parts[0]):
      findings.append((path, 0, "R7", f"project name '{parts[0]}' is not PascalCase"))
    findings.extend(check_spelling_of_name(path, parts[0], "project name"))
    projects.append(ProjectModel.load_project(root, path))
  project_names = {project.name for project in projects}

  solutions = ProjectModel.find_solutions(files)
  if len(solutions) > 1:
    findings.append((solutions[1], 0, "§3", f"more than one solution at the root: {', '.join(solutions)}"))
  elif not solutions and project_paths:
    findings.append(
      (project_paths[0], 0, "§3", "there are projects and no solution at the root; builds go through the solution")
    )
  for solution_path in solutions[:1]:
    solution = ProjectModel.load_solution(root, solution_path)
    for platform in sorted(solution.platforms - {PLATFORM}):
      findings.append((solution_path, 0, "§3", f"names the platform '{platform}'; x64 is the only platform"))
    if PLATFORM not in solution.platforms:
      findings.append(
        (solution_path, 0, "§3", "does not declare the x64 platform; state it rather than inherit a default")
      )
    for build_type in sorted(solution.build_types - set(CONFIGURATIONS)):
      findings.append(
        (solution_path, 0, "§3", f"names the configuration '{build_type}'; Debug and Release are the only two")
      )
    for path in sorted(set(project_paths) - set(solution.projects)):
      findings.append((path, 0, "§3", f"is not in {solution_path}; a project outside the solution is built by nothing"))
    for path in sorted(set(solution.projects) - files_on_disk):
      findings.append((solution_path, 0, "§3", f"lists '{path}', which does not exist"))

  findings.extend(check_places_and_names(files, project_names))
  findings.extend(check_header_filter(root, files, project_names))

  sources = 0
  for project in projects:
    filters_path = project.path + ".filters"
    filters = ProjectModel.load_filters(root, filters_path) if filters_path in files_on_disk else None
    findings.extend(check_build_shape(project, project_names))
    findings.extend(check_shaders(project))
    findings.extend(check_registration(project, filters, files_on_disk))
    if filters is not None:
      findings.extend(check_filters(filters))

  for name in files:
    suffix = Path(name).suffix
    parts = name.split("/")
    if parts[0] not in project_names or suffix not in (*SOURCE_EXTENSIONS, SHADER_EXTENSION):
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
