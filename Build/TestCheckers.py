#!/usr/bin/env python3
"""Self-tests for the checkers in this folder.

A checker that is wrong is worse than a checker that is missing: it is a green tick over a rule
nobody is enforcing. Each test here builds a small throwaway repository that conforms to AGENTS.md,
breaks exactly one rule in it, and expects exactly that rule to be reported.

  python Build/TestCheckers.py

The tests that need clang-format or clang-tidy are skipped when the tool is not installed, and say so.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

BUILD = Path(__file__).resolve().parent
sys.path.insert(0, str(BUILD))

import CheckProjectFiles  # noqa: E402
import ProjectModel  # noqa: E402
import RunClangTidy  # noqa: E402

REPO_ROOT = BUILD.parent

# ── The fixture: a tree that conforms ─────────────────────────────────────────────────────────

SCENE_TARGET_H = """#pragma once

namespace Engine
{

class SceneTarget
{
public:
  [[nodiscard]] int WidthPixels() const noexcept;

private:
  int m_widthPixels = 0;
};

} // namespace Engine
"""

SCENE_TARGET_CPP = """#include "pch.h"

#include "SceneTarget.h"

namespace Engine
{

int SceneTarget::WidthPixels() const noexcept
{
  return m_widthPixels;
}

} // namespace Engine
"""

SUITE_SMOKE_CPP = """#include "pch.h"

#include "SceneTarget.h"

namespace EngineTests
{

int SmokeWidthPixels()
{
  const Engine::SceneTarget target;
  return target.WidthPixels();
}

} // namespace EngineTests
"""

VERTEX_SHADER = """float4 main(float3 position : POSITION) : SV_POSITION
{
  return float4(position, 1.0f);
}
"""

PIXEL_SHADER = """float4 main() : SV_TARGET
{
  return float4(0.0f, 1.0f, 0.0f, 1.0f);
}
"""

SOLUTION = """<Solution>
  <Configurations>
    <Platform Name="ARM64" />
    <Platform Name="x64" />
  </Configurations>
  <Project Path="Engine/Engine.vcxproj" />
  <Project Path="Tests/EngineTests/EngineTests.vcxproj" />
</Solution>
"""


def _definition_group(configuration: str, includes: str) -> str:
  debug = configuration == "Debug"
  optimised = folding = ""
  if not debug:
    optimised = (
      "\n      <FunctionLevelLinking>true</FunctionLevelLinking>\n      <IntrinsicFunctions>true</IntrinsicFunctions>"
    )
    folding = (
      "\n      <EnableCOMDATFolding>true</EnableCOMDATFolding>\n      <OptimizeReferences>true</OptimizeReferences>"
    )
  return f"""  <ItemDefinitionGroup Condition="'$(Configuration)'=='{configuration}'">
    <ClCompile>
      <WarningLevel>Level4</WarningLevel>
      <TreatWarningAsError>true</TreatWarningAsError>
      <SDLCheck>true</SDLCheck>{optimised}
      <PreprocessorDefinitions>{"_DEBUG" if debug else "NDEBUG"};%(PreprocessorDefinitions)</PreprocessorDefinitions>
      <ConformanceMode>true</ConformanceMode>
      <LanguageStandard>stdcpplatest</LanguageStandard>
      <FloatingPointModel>Precise</FloatingPointModel>
      <EnableEnhancedInstructionSet Condition="'$(Platform)'=='x64'">AdvancedVectorExtensions2</EnableEnhancedInstructionSet>
      <EnableEnhancedInstructionSet Condition="'$(Platform)'=='ARM64'">CPUExtensionRequirementsARMv87</EnableEnhancedInstructionSet>
      <PrecompiledHeader>Use</PrecompiledHeader>
      <PrecompiledHeaderFile>pch.h</PrecompiledHeaderFile>
      <AdditionalIncludeDirectories>{includes}%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
    <FXCompile>
      <ShaderModel>6.7</ShaderModel>
      <HeaderFileOutput>$(ProjectDir)CompiledShader\\%(Filename).h</HeaderFileOutput>
      <VariableName>g_%(Filename)</VariableName>
      <ObjectFileOutput />
    </FXCompile>
    <Link>
      <GenerateDebugInformation>true</GenerateDebugInformation>{folding}
    </Link>
  </ItemDefinitionGroup>
"""


def _property_group(configuration: str, kind: str) -> str:
  debug = configuration == "Debug"
  whole_program = "" if debug else "\n    <WholeProgramOptimization>true</WholeProgramOptimization>"
  return f"""  <PropertyGroup Condition="'$(Configuration)'=='{configuration}'" Label="Configuration">
    <ConfigurationType>{kind}</ConfigurationType>
    <UseDebugLibraries>{"true" if debug else "false"}</UseDebugLibraries>
    <PlatformToolset>v145</PlatformToolset>{whole_program}
    <CharacterSet>Unicode</CharacterSet>
  </PropertyGroup>
"""


def project_xml(
  name: str, kind: str, headers: list[str], sources: list[str], shaders: list[str], includes: str = ""
) -> str:
  compiles = "".join(
    f'    <ClCompile Include="{source}">\n      <PrecompiledHeader>Create</PrecompiledHeader>\n    </ClCompile>\n'
    if source == "pch.cpp"
    else f'    <ClCompile Include="{source}" />\n'
    for source in sources
  )
  shader_items = "".join(
    f'    <FXCompile Include="Shader\\{shader}">\n'
    f"      <ShaderType>{'Vertex' if shader.endswith('VS.hlsl') else 'Pixel'}</ShaderType>\n"
    "    </FXCompile>\n"
    for shader in shaders
  )
  return (
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">\n'
    '  <ItemGroup Label="ProjectConfigurations">\n'
    + "".join(
      f'    <ProjectConfiguration Include="{configuration}|{platform}">\n'
      f"      <Configuration>{configuration}</Configuration>\n      <Platform>{platform}</Platform>\n"
      "    </ProjectConfiguration>\n"
      for configuration in ProjectModel.CONFIGURATIONS
      for platform in ProjectModel.PLATFORMS
    )
    + "  </ItemGroup>\n"
    '  <PropertyGroup Label="Globals">\n'
    f"    <VCProjectVersion>18.0</VCProjectVersion>\n    <RootNamespace>{name}</RootNamespace>\n"
    "    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>\n  </PropertyGroup>\n"
    '  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.Default.props" />\n'
    + _property_group("Debug", kind)
    + _property_group("Release", kind)
    + '  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.props" />\n'
    '  <ImportGroup Label="PropertySheets">\n'
    '    <Import Project="$(UserRootDir)\\Microsoft.Cpp.$(Platform).user.props"'
    " Condition=\"exists('$(UserRootDir)\\Microsoft.Cpp.$(Platform).user.props')\" />\n"
    "  </ImportGroup>\n"
    + _definition_group("Debug", includes)
    + _definition_group("Release", includes)
    + "  <ItemGroup>\n"
    + "".join(f'    <ClInclude Include="{header}" />\n' for header in headers)
    + "  </ItemGroup>\n  <ItemGroup>\n"
    + compiles
    + "  </ItemGroup>\n"
    + (f"  <ItemGroup>\n{shader_items}  </ItemGroup>\n" if shaders else "")
    + '  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.targets" />\n'
    "</Project>\n"
  )


def filters_xml(placement: dict[str, tuple[str, str]]) -> str:
  """placement: path -> (item kind, filter name)."""
  names = sorted({name for _, name in placement.values()})
  declared = "".join(f'    <Filter Include="{name}" />\n' for name in names)
  items = "".join(
    f'    <{kind} Include="{path}">\n      <Filter>{name}</Filter>\n    </{kind}>\n'
    for path, (kind, name) in placement.items()
  )
  return (
    '<?xml version="1.0" encoding="utf-8"?>\n'
    '<Project ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">\n'
    f"  <ItemGroup>\n{declared}  </ItemGroup>\n  <ItemGroup>\n{items}  </ItemGroup>\n</Project>\n"
  )


ENGINE_FILTERS = {
  "pch.h": ("ClInclude", "Precompiled"),
  "pch.cpp": ("ClCompile", "Precompiled"),
  "SceneTarget.h": ("ClInclude", "Rendering"),
  "SceneTarget.cpp": ("ClCompile", "Rendering"),
  "Shader\\SceneVS.hlsl": ("FXCompile", "Shader"),
  "Shader\\ScenePS.hlsl": ("FXCompile", "Shader"),
}

TESTS_FILTERS = {
  "pch.h": ("ClInclude", "Precompiled"),
  "pch.cpp": ("ClCompile", "Precompiled"),
  "SuiteSmoke.cpp": ("ClCompile", "Suites"),
}


class Tree:
  """A throwaway repository shaped the way AGENTS.md says this one is."""

  def __init__(self, with_projects: bool = True) -> None:
    self.root = Path(tempfile.mkdtemp(prefix="CheckerFixture")).resolve()
    subprocess.run(["git", "-c", "init.defaultBranch=main", "init", "-q", str(self.root)], check=True)
    for name in (".clang-format", ".gitignore"):
      shutil.copyfile(REPO_ROOT / name, self.root / name)
    tidy = (REPO_ROOT / ".clang-tidy").read_text(encoding="utf-8")
    # The repository's own list of projects, swapped for the fixture's.
    filtered = re.sub(r"(?m)^(HeaderFilterRegex: ')\([^()]*\)", r"\1(Engine|[A-Za-z0-9]+Tests)", tidy, count=1)
    self.write(".clang-tidy", filtered)
    if not with_projects:
      return

    self.write("Fixture.slnx", SOLUTION)
    engine_sources = (["pch.h", "SceneTarget.h"], ["pch.cpp", "SceneTarget.cpp"], ["SceneVS.hlsl", "ScenePS.hlsl"])
    self.write("Engine/Engine.vcxproj", project_xml("Engine", "StaticLibrary", *engine_sources))
    self.write("Engine/Engine.vcxproj.filters", filters_xml(ENGINE_FILTERS))
    self.write("Engine/pch.h", "#pragma once\n")
    self.write("Engine/pch.cpp", '#include "pch.h"\n')
    self.write("Engine/SceneTarget.h", SCENE_TARGET_H)
    self.write("Engine/SceneTarget.cpp", SCENE_TARGET_CPP)
    self.write("Engine/Shader/SceneVS.hlsl", VERTEX_SHADER)
    self.write("Engine/Shader/ScenePS.hlsl", PIXEL_SHADER)

    tests_xml = project_xml(
      "EngineTests", "DynamicLibrary", ["pch.h"], ["pch.cpp", "SuiteSmoke.cpp"], [], "$(SolutionDir)Engine;"
    )
    self.write("Tests/EngineTests/EngineTests.vcxproj", tests_xml)
    self.write("Tests/EngineTests/EngineTests.vcxproj.filters", filters_xml(TESTS_FILTERS))
    self.write("Tests/EngineTests/pch.h", "#pragma once\n")
    self.write("Tests/EngineTests/pch.cpp", '#include "pch.h"\n')
    self.write("Tests/EngineTests/SuiteSmoke.cpp", SUITE_SMOKE_CPP)

  def write(self, relative: str, text: str) -> None:
    path = self.root / relative
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")

  def read(self, relative: str) -> str:
    return (self.root / relative).read_text(encoding="utf-8")

  def edit(self, relative: str, old: str, new: str, count: int = 1) -> None:
    text = self.read(relative)
    if old not in text:
      raise AssertionError(f"{relative} does not contain {old!r}")
    self.write(relative, text.replace(old, new, count))

  def edit_last(self, relative: str, old: str, new: str) -> None:
    """Replace the LAST occurrence: in a project file that is the Release half."""
    text = self.read(relative)
    index = text.rfind(old)
    if index < 0:
      raise AssertionError(f"{relative} does not contain {old!r}")
    self.write(relative, text[:index] + new + text[index + len(old) :])

  def findings(self) -> list[str]:
    found, _ = CheckProjectFiles.check_tree(self.root)
    return [
      f"[{rule}] {path}:{line}: {message}" if line else f"[{rule}] {path}: {message}"
      for path, line, rule, message in found
    ]

  def run(self, script: str, *arguments: str) -> subprocess.CompletedProcess[str]:
    command = [sys.executable, str(BUILD / script), "--root", str(self.root), *arguments]
    return subprocess.run(command, capture_output=True, text=True, encoding="utf-8", errors="replace", check=False)


class CheckerTest(unittest.TestCase):
  def tree(self, with_projects: bool = True) -> Tree:
    tree = Tree(with_projects)
    self.addCleanup(shutil.rmtree, tree.root, ignore_errors=True)
    return tree

  def assert_finding(self, tree: Tree, rule: str, *fragments: str) -> None:
    findings = tree.findings()
    for finding in findings:
      if finding.startswith(f"[{rule}]") and all(fragment in finding for fragment in fragments):
        return
    self.fail(f"expected a [{rule}] finding containing {fragments}; got:\n  " + "\n  ".join(findings or ["nothing"]))

  def assert_clean(self, tree: Tree) -> None:
    self.assertEqual(tree.findings(), [])


# ── CheckProjectFiles ─────────────────────────────────────────────────────────────────────────


class ConformingTree(CheckerTest):
  def test_the_fixture_is_clean(self) -> None:
    self.assert_clean(self.tree())

  def test_an_empty_tree_is_clean(self) -> None:
    tree = self.tree(with_projects=False)
    self.assert_clean(tree)
    for script in ("CheckProjectFiles.py", "CheckFormat.py", "RunClangTidy.py"):
      result = tree.run(script)
      self.assertEqual(result.returncode, 0, f"{script}: {result.stdout}{result.stderr}")

  def test_the_script_exits_1_on_a_finding(self) -> None:
    tree = self.tree()
    tree.write("Engine/Stray.cpp", '#include "pch.h"\n')
    result = tree.run("CheckProjectFiles.py")
    self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
    self.assertIn("Engine/Stray.cpp: [R7]", result.stdout)

  def test_build_output_is_not_seen(self) -> None:
    tree = self.tree()
    tree.write("Engine/CompiledShader/SceneVS.h", "const unsigned char g_SceneVS[] = {0};\n")
    tree.write("Engine/x64/Debug/Engine.log", "ignored\n")
    self.assert_clean(tree)

  def test_projection_headers_are_not_seen(self) -> None:
    # What C++/WinRT writes: SDK names, a prefix on every interface, and a folder two levels deep.
    tree = self.tree()
    tree.write("Engine/Generated Files/winrt/impl/Windows.Foundation.0.h", "struct IClosable;\nint colour;\n")
    self.assert_clean(tree)

  def test_a_project_capability_is_not_a_file(self) -> None:
    tree = self.tree()
    capability = '  <ItemGroup>\n    <ProjectCapability Include="Msix" />\n  </ItemGroup>\n</Project>\n'
    tree.edit("Engine/Engine.vcxproj", "</Project>\n", capability)
    self.assert_clean(tree)


class Registration(CheckerTest):
  def test_a_source_file_missing_from_the_project(self) -> None:
    tree = self.tree()
    tree.write("Engine/Stray.cpp", '#include "pch.h"\n')
    self.assert_finding(tree, "R7", "Engine/Stray.cpp", "is not in Engine/Engine.vcxproj")

  def test_a_listed_file_missing_from_disk(self) -> None:
    tree = self.tree()
    (tree.root / "Engine/SceneTarget.cpp").unlink()
    self.assert_finding(tree, "R7", "lists 'SceneTarget.cpp', which is not on disk")

  def test_a_file_missing_from_the_filters(self) -> None:
    tree = self.tree()
    placement = {path: place for path, place in ENGINE_FILTERS.items() if path != "SceneTarget.h"}
    tree.write("Engine/Engine.vcxproj.filters", filters_xml(placement))
    self.assert_finding(tree, "R7", "Engine.vcxproj.filters", "does not list 'SceneTarget.h'")

  def test_a_source_file_listed_as_the_wrong_kind(self) -> None:
    tree = self.tree()
    tree.edit("Engine/Engine.vcxproj", '<ClCompile Include="SceneTarget.cpp" />', '<None Include="SceneTarget.cpp" />')
    self.assert_finding(tree, "R7", "Engine/SceneTarget.cpp", "must be a <ClCompile>")

  def test_a_project_without_filters(self) -> None:
    tree = self.tree()
    (tree.root / "Engine/Engine.vcxproj.filters").unlink()
    self.assert_finding(tree, "R7", "has no .vcxproj.filters")

  def test_a_project_missing_from_the_solution(self) -> None:
    tree = self.tree()
    tree.edit("Fixture.slnx", '  <Project Path="Tests/EngineTests/EngineTests.vcxproj" />\n', "")
    self.assert_finding(tree, "§3", "Tests/EngineTests/EngineTests.vcxproj", "is not in Fixture.slnx")

  def test_a_project_missing_from_the_header_filter(self) -> None:
    tree = self.tree()
    tree.edit(".clang-tidy", "(Engine|", "(")
    self.assert_finding(tree, "§1", "does not match headers of the project 'Engine'")

  def test_a_stale_name_in_the_header_filter(self) -> None:
    tree = self.tree()
    tree.edit(".clang-tidy", "(Engine|", "(Engine|Renderer|")
    self.assert_finding(tree, "§1", "names 'Renderer', which is not a project")


class NamesAndPlaces(CheckerTest):
  def test_a_header_in_a_subdirectory(self) -> None:
    tree = self.tree()
    tree.write("Engine/Rendering/Camera.h", "#pragma once\n")
    self.assert_finding(tree, "§2", "Engine/Rendering/Camera.h", "linted by nothing")

  def test_source_outside_every_project(self) -> None:
    tree = self.tree()
    tree.write("Loose.cpp", "int g_loose = 0;\n")
    self.assert_finding(tree, "§2", "Loose.cpp", "outside every project folder")

  def test_a_test_project_outside_the_tests_folder(self) -> None:
    tree = self.tree()
    tree.write("EngineTests/EngineTests.vcxproj", tree.read("Tests/EngineTests/EngineTests.vcxproj"))
    self.assert_finding(tree, "§2", "EngineTests/EngineTests.vcxproj", "a test project sits at Tests/")

  def test_reference_material_is_not_source(self) -> None:
    tree = self.tree()
    tree.write("Design/Art/Model/tools/test_reader.cpp", "int   colour;\n")
    self.assert_clean(tree)
    self.assertEqual(tree.run("CheckFormat.py").returncode, 0)

  def test_an_extension_that_is_not_used(self) -> None:
    tree = self.tree()
    tree.write("Engine/Camera.hpp", "#pragma once\n")
    self.assert_finding(tree, "R7", "Engine/Camera.hpp", "'.hpp' is not used here")

  def test_a_file_name_that_is_not_pascal_case(self) -> None:
    tree = self.tree()
    tree.write("Engine/scene_camera.h", "#pragma once\n")
    self.assert_finding(tree, "R7", "Engine/scene_camera.h", "PascalCase")

  def test_a_shader_outside_the_shader_folder(self) -> None:
    tree = self.tree()
    tree.write("Engine/GlowPS.hlsl", PIXEL_SHADER)
    self.assert_finding(tree, "§2", "Engine/GlowPS.hlsl", "belongs in Engine/Shader/")

  def test_a_shader_named_for_no_stage(self) -> None:
    tree = self.tree()
    tree.write("Engine/Shader/Common.hlsli", "// shared\n")
    self.assert_finding(tree, "§2", "Engine/Shader/Common.hlsli", "<Shader>VS.hlsl and <Shader>PS.hlsl only")

  def test_a_shader_that_writes_an_object_file(self) -> None:
    tree = self.tree()
    tree.edit("Engine/Engine.vcxproj", "      <ObjectFileOutput />\n", "", count=2)
    self.assert_finding(tree, "§2", "Shader/SceneVS.hlsl", "ObjectFileOutput must be stated and empty")

  def test_a_shader_of_another_shader_model(self) -> None:
    tree = self.tree()
    tree.edit("Engine/Engine.vcxproj", "<ShaderModel>6.7</ShaderModel>", "<ShaderModel>5.1</ShaderModel>", count=2)
    self.assert_finding(tree, "§2", "Shader/SceneVS.hlsl", "ShaderModel is '5.1'; it must be '6.7'")

  def test_a_shader_without_a_shader_model(self) -> None:
    tree = self.tree()
    tree.edit("Engine/Engine.vcxproj", "      <ShaderModel>6.7</ShaderModel>\n", "", count=2)
    self.assert_finding(tree, "§2", "Shader/ScenePS.hlsl", "ShaderModel is not set")

  def test_a_shader_of_the_wrong_type(self) -> None:
    tree = self.tree()
    tree.edit("Engine/Engine.vcxproj", "<ShaderType>Vertex</ShaderType>", "<ShaderType>Pixel</ShaderType>")
    self.assert_finding(tree, "§2", "Shader/SceneVS.hlsl", "a VS file is 'Vertex'")

  def test_tracked_build_output(self) -> None:
    tree = self.tree()
    tree.write("Engine/CompiledShader/SceneVS.h", "const unsigned char g_SceneVS[] = {0};\n")
    subprocess.run(["git", "-C", str(tree.root), "add", "-f", "Engine/CompiledShader/SceneVS.h"], check=True)
    self.assert_finding(tree, "§2", "Engine/CompiledShader/:", "Engine/CompiledShader/SceneVS.h", "is tracked")
    self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_a_tracked_app_package(self) -> None:
    tree = self.tree()
    tree.write("AppPackages/Game/Game_1.0.0.0_x64_Debug_Test/Install.ps1", "Write-Output 'install'\n")
    subprocess.run(["git", "-C", str(tree.root), "add", "-f", "AppPackages"], check=True)
    self.assert_finding(tree, "§2", "AppPackages/:", "is tracked")
    self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_tracked_projection_headers_are_one_finding(self) -> None:
    tree = self.tree()
    for name in ("winrt/base.h", "winrt/impl/Windows.Foundation.0.h"):
      tree.write(f"Engine/Generated Files/{name}", "struct IClosable;\n")
    subprocess.run(["git", "-C", str(tree.root), "add", "-f", "Engine/Generated Files"], check=True)
    self.assert_finding(tree, "§2", "Engine/Generated Files/:", "2 tracked files", "is tracked")
    self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_package_images_have_a_folder(self) -> None:
    tree = self.tree()
    tree.write("Engine/Assets/StoreLogo.png", "not really a picture\n")
    self.assert_clean(tree)

  def test_the_package_image_folder_holds_images_only(self) -> None:
    tree = self.tree()
    tree.write("Engine/Assets/Palette.h", "#pragma once\n")
    self.assert_finding(tree, "§2", "Engine/Assets/Palette.h", "linted by nothing")

  def test_the_package_image_folder_is_flat(self) -> None:
    tree = self.tree()
    tree.write("Engine/Assets/Dark/StoreLogo.png", "not really a picture\n")
    self.assert_finding(tree, "§2", "Engine/Assets/Dark/StoreLogo.png", "a project folder is flat")

  def test_package_content_has_a_folder_for_each_kind(self) -> None:
    tree = self.tree()
    tree.write("Engine/Assets/Models/soldier.cmo", "not really a model\n")
    tree.write("Engine/Assets/Sites/LowWall.cmo", "not really a building\n")
    tree.write("Engine/Assets/Landscape/Landscape.ground", "not really a ground\n")
    tree.write("Engine/Assets/Landscape/Landscape.places", "not really a table\n")
    tree.write("Engine/Assets/Landscape/Landscape.pack", "not really a pack\n")
    tree.write("Engine/Assets/Effects/glow.dds", "not really a texture\n")
    tree.write("Engine/Assets/Hud/dash.dds", "not really an icon\n")
    tree.write("Engine/Assets/Surfaces/rock_tone.dds", "not really a tile\n")
    tree.write("Engine/Assets/Sounds/Dash.wav", "not really a sound\n")
    self.assert_clean(tree)

  def test_a_content_folder_holds_its_own_kind_only(self) -> None:
    tree = self.tree()
    tree.write("Engine/Assets/Models/glow.dds", "not really a texture\n")
    self.assert_finding(tree, "§2", "Engine/Assets/Models/glow.dds", "a project folder is flat")

  def test_a_content_folder_holds_no_header(self) -> None:
    tree = self.tree()
    tree.write("Engine/Assets/Models/Rig.h", "#pragma once\n")
    self.assert_finding(tree, "§2", "Engine/Assets/Models/Rig.h", "linted by nothing")

  def test_a_model_is_the_one_in_design_art(self) -> None:
    tree = self.tree()
    tree.write("Design/Art/Site/LowWall.cmo", "a wall\n")
    tree.write("Design/Art/Site/Capital.cmo", "a model the game does not have\n")
    tree.write("Engine/Assets/Sites/LowWall.cmo", "a wall\n")
    tree.write("Engine/Assets/Models/rifle.cmo", "a model with no original\n")
    self.assert_clean(tree)
    tree.write("Design/Art/Site/LowWall.cmo", "a higher wall\n")
    self.assert_finding(tree, "ADR-052", "Engine/Assets/Sites/LowWall.cmo", "differs from Design/Art/Site/LowWall.cmo")
    self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_a_model_has_one_original_and_one_copy(self) -> None:
    tree = self.tree()
    for path in ("Design/Art/Site/LowWall.cmo", "Design/Art/Hub/LowWall.cmo", "Engine/Assets/Sites/LowWall.cmo"):
      tree.write(path, "a wall\n")
    self.assert_finding(tree, "ADR-052", "more than one original")
    tree = self.tree()
    for path in ("Engine/Assets/Models/LowWall.cmo", "Engine/Assets/Sites/LowWall.cmo"):
      tree.write(path, "a wall\n")
    self.assert_finding(tree, "ADR-052", "has the name of")

  def test_a_filter_by_kind_of_file(self) -> None:
    tree = self.tree()
    placement = dict(ENGINE_FILTERS)
    placement["SceneTarget.h"] = ("ClInclude", "Header Files")
    placement["SceneTarget.cpp"] = ("ClCompile", "Source Files")
    tree.write("Engine/Engine.vcxproj.filters", filters_xml(placement))
    self.assert_finding(tree, "§2", "filter 'Header Files' groups by kind of file")
    self.assert_finding(tree, "§2", "a .h sits with its .cpp")


class Packages(CheckerTest):
  PROJECT = "Engine/Engine.vcxproj"
  IMPORT = (
    '  <Import Project="..\\packages\\Fast.Transport.1.2.3\\build\\native\\Fast.Transport.targets" />\n</Project>\n'
  )
  CONFIG = '<?xml version="1.0" encoding="utf-8"?>\n<packages>\n  <package id="Fast.Transport" version="1.2.3" targetFramework="native" />\n</packages>\n'

  def admitted(self) -> Tree:
    tree = self.tree()
    tree.edit(self.PROJECT, "</Project>\n", self.IMPORT)
    tree.write("Engine/packages.config", self.CONFIG)
    tree.write("Design/ADR/ADR-001-transport.md", "# ADR-001\n\n`Fast.Transport` is admitted.\n")
    return tree

  def test_an_admitted_package(self) -> None:
    self.assert_clean(self.admitted())

  def test_an_import_that_is_not_listed(self) -> None:
    tree = self.admitted()
    tree.write("Engine/packages.config", self.CONFIG.replace("1.2.3", "1.2.4"))
    self.assert_finding(
      tree, "R14", "imports the package 'Fast.Transport.1.2.3', which its packages.config does not list"
    )

  def test_a_listed_package_that_is_not_imported(self) -> None:
    tree = self.admitted()
    tree.edit(self.PROJECT, self.IMPORT, "</Project>\n")
    self.assert_finding(tree, "R14", "lists 'Fast.Transport.1.2.3', which Engine/Engine.vcxproj does not import")

  def test_a_package_no_adr_names(self) -> None:
    tree = self.admitted()
    tree.write("Design/ADR/ADR-001-transport.md", "# ADR-001\n\nNothing is admitted.\n")
    self.assert_finding(tree, "R14", "lists the package 'Fast.Transport', which no ADR in Design/ADR/ names")

  def test_committed_packages(self) -> None:
    tree = self.admitted()
    tree.write("packages/Fast.Transport.1.2.3/include/transport.h", "#pragma once\n")
    subprocess.run(["git", "-C", str(tree.root), "add", "-f", "packages"], check=True)
    self.assert_finding(tree, "§2", "packages/:", "is tracked")
    self.assertEqual(len(tree.findings()), 1, tree.findings())


class Spelling(CheckerTest):
  def test_an_identifier(self) -> None:
    tree = self.tree()
    tree.edit("Engine/SceneTarget.h", "int m_widthPixels = 0;", "int m_widthPixels = 0;\n  int m_baseColour = 0;")
    self.assert_finding(tree, "R11", "Engine/SceneTarget.h:13", "'m_baseColour' spells 'Colour'; write 'Color'")

  def test_prose_is_not_checked(self) -> None:
    tree = self.tree()
    tree.edit(
      "Engine/SceneTarget.cpp",
      "  return m_widthPixels;",
      '  // The colour is normalised here.\n  const char* label = "grey centre";\n  (void)label;\n'
      "  return m_widthPixels;",
    )
    self.assert_clean(tree)

  def test_a_file_name(self) -> None:
    tree = self.tree()
    tree.write("Engine/ColourGrading.h", "#pragma once\n")
    self.assert_finding(tree, "R11", "Engine/ColourGrading.h", "file name")

  def test_a_shader_identifier(self) -> None:
    tree = self.tree()
    tree.edit("Engine/Shader/ScenePS.hlsl", "float4 main()", "static const float GREY_LEVEL = 0.5f;\nfloat4 main()")
    self.assert_finding(tree, "R11", "Engine/Shader/ScenePS.hlsl:1", "write 'GRAY'")

  def test_the_families(self) -> None:
    expected = {
      "colours": "colors",
      "behaviour": "behavior",
      "initialise": "initialize",
      "uninitialised": "uninitialized",
      "serialisation": "serialization",
      "synchronising": "synchronizing",
      "emphasise": "emphasize",
      "centred": "centered",
      "centrepiece": "centerpiece",
      "manoeuvred": "maneuvered",
      "manoeuvring": "maneuvering",
      "kilometres": "kilometers",
      "grey": "gray",
      "cancelled": "canceled",
      "analyser": "analyzer",
      "armoury": "armory",
    }
    for word, american in expected.items():
      self.assertEqual(CheckProjectFiles.american_spelling(word), american, word)

  def test_words_that_only_look_british(self) -> None:
    for word in (
      "analyses",
      "emphasis",
      "synthesis",
      "polaris",
      "programmer",
      "precise",
      "raise",
      "otherwise",
      "color",
      "center",
      "meter",
      "parameter",
      "central",
      "gray",
      "canceled",
      "license",
      "exercise",
    ):
      self.assertIsNone(CheckProjectFiles.american_spelling(word), word)


class Affixes(CheckerTest):
  def affix(self, declaration: str) -> list[str]:
    code = CheckProjectFiles.code_only(declaration)
    return [message for _, _, _, message in CheckProjectFiles.check_type_affixes("Engine/Probe.h", code)]

  def test_banned_affixes(self) -> None:
    for declaration, affix in (
      ("class TransportBase {};", "Base"),
      ("class AbstractTransport {};", "Abstract"),
      ("class BaseTransport {};", "Base"),
      ("struct TransportImpl;", "Impl"),
      ("struct Impl;", "Impl"),
      ("class ITransport {};", "I"),
      ("class CTransport {};", "C"),
      ("struct SVertex {};", "S"),
      ("enum class EState { Idle };", "E"),
      ("using Handle_t = int;", "_t"),
      ("typedef unsigned int Index_t;", "_t"),
      ("template <typename T>\nconcept IDrawable = true;", "I"),
    ):
      messages = self.affix(declaration)
      self.assertEqual(len(messages), 1, f"{declaration}: {messages}")
      self.assertIn(f"'{affix}'", messages[0], declaration)

  def test_names_that_are_fine(self) -> None:
    for declaration in (
      "class Transport {};",
      "class UdpTransport final : public Transport {};",
      "struct ID3D12Device;",
      "struct IDXGISwapChain4;",
      "struct IUnknown;",
      "class Database {};",
      "class Baseline {};",
      "class EnergyBolt {};",
      "class Scanner {};",
      "class Implant {};",
      "enum class Channel { Red };",
      "template <class Impl, class TBase>\nvoid Visit();",
      "using Count = int;",
      "// class TransportBase {};",
      'const char* g_text = "class TransportBase";',
    ):
      self.assertEqual(self.affix(declaration), [], declaration)

  def test_an_affix_in_the_tree(self) -> None:
    tree = self.tree()
    tree.edit("Engine/SceneTarget.h", "class SceneTarget\n", "class SceneTargetBase\n")
    self.assert_finding(tree, "R2", "Engine/SceneTarget.h:6", "'SceneTargetBase' carries the suffix 'Base'")


class CodeOnly(unittest.TestCase):
  def test_comments_and_literals_are_blanked(self) -> None:
    text = (
      "int a = 1; // colour\n/* grey\n   centre */ int b = 'c'; const char* s = \"colour \\\" grey\";\nint c = 1'000;\n"
    )
    code = CheckProjectFiles.code_only(text)
    self.assertEqual(len(code), len(text))
    self.assertEqual(code.count("\n"), text.count("\n"))
    for word in ("colour", "grey", "centre"):
      self.assertNotIn(word, code)
    self.assertIn("int a = 1;", code)
    self.assertIn("int b =", code)
    self.assertIn("int c = 1'000;", code)

  def test_raw_strings(self) -> None:
    text = 'const char* s = R"x(colour " grey)x"; int centreLine = 0;\n'
    code = CheckProjectFiles.code_only(text)
    self.assertNotIn("colour", code)
    self.assertNotIn("grey", code)
    self.assertIn("centreLine", code)


class BuildShape(CheckerTest):
  PROJECT = "Engine/Engine.vcxproj"

  def test_a_required_setting_changed_in_release(self) -> None:
    tree = self.tree()
    tree.edit_last(self.PROJECT, "<WarningLevel>Level4</WarningLevel>", "<WarningLevel>Level3</WarningLevel>")
    self.assert_finding(tree, "§3", "Release: ClCompile WarningLevel is 'Level3'; it must be 'Level4'")
    self.assert_finding(tree, "§3", "WarningLevel is 'Level4' in Debug and 'Level3' in Release")

  def test_each_required_setting(self) -> None:
    for name in (
      "LanguageStandard",
      "ConformanceMode",
      "TreatWarningAsError",
      "FloatingPointModel",
    ):
      tree = self.tree()
      text = tree.read(self.PROJECT)
      tree.write(self.PROJECT, re.sub(rf"\s*<{name}>[^<]*</{name}>", "", text))
      # Missing from all four builds is one mistake, and it is reported as one.
      self.assert_finding(tree, "§3", f"Engine/Engine.vcxproj: ClCompile {name} is not set")
      self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_a_required_setting_missing_from_one_configuration(self) -> None:
    tree = self.tree()
    tree.edit(self.PROJECT, "      <ConformanceMode>true</ConformanceMode>\n", "")
    self.assert_finding(tree, "§3", "Debug: ClCompile ConformanceMode is not set")

  def test_the_instruction_set_on_x64(self) -> None:
    tree = self.tree()
    text = tree.read(self.PROJECT)
    tree.write(self.PROJECT, re.sub(r"\s*<EnableEnhancedInstructionSet[^<]*'x64'[^<]*</\w+>", "", text))
    self.assert_finding(tree, "§3", "x64: ClCompile EnableEnhancedInstructionSet is not set")
    self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_the_instruction_set_on_arm64(self) -> None:
    tree = self.tree()
    text = tree.read(self.PROJECT)
    tree.write(self.PROJECT, re.sub(r"\s*<EnableEnhancedInstructionSet[^<]*'ARM64'[^<]*</\w+>", "", text))
    self.assert_finding(tree, "§3", "ARM64: ClCompile EnableEnhancedInstructionSet is not set")
    self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_another_instruction_set_on_arm64(self) -> None:
    tree = self.tree()
    tree.edit(self.PROJECT, "CPUExtensionRequirementsARMv87", "CPUExtensionRequirementsARMv82", 2)
    self.assert_finding(tree, "§3", "ARM64: ClCompile EnableEnhancedInstructionSet is 'CPUExtensionRequirementsARMv82'")
    self.assertEqual(len(tree.findings()), 1, tree.findings())

  def test_the_platforms_disagree(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      "      <SDLCheck>true</SDLCheck>",
      "      <SDLCheck Condition=\"'$(Platform)'=='x64'\">true</SDLCheck>",
      2,
    )
    self.assert_finding(tree, "§3", "ClCompile: SDLCheck is 'true' in x64 and not set in ARM64")

  def test_a_project_without_arm64(self) -> None:
    tree = self.tree()
    text = tree.read(self.PROJECT)
    tree.write(
      self.PROJECT,
      re.sub(r'\s*<ProjectConfiguration Include="\w+\|ARM64">.*?</ProjectConfiguration>', "", text, flags=re.S),
    )
    self.assert_finding(tree, "§3", "configurations are ['Debug|x64', 'Release|x64']")

  def test_a_solution_without_arm64(self) -> None:
    tree = self.tree()
    tree.edit("Fixture.slnx", '    <Platform Name="ARM64" />\n', "")
    self.assert_finding(tree, "§3", "Fixture.slnx", "does not declare the ARM64 platform")

  def test_the_toolset(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT, "<PlatformToolset>v145</PlatformToolset>", "<PlatformToolset>v143</PlatformToolset>", count=2
    )
    self.assert_finding(tree, "§3", "Engine/Engine.vcxproj: PlatformToolset is 'v143'; it must be 'v145'")

  def test_release_loses_an_include_directory(self) -> None:
    tree = self.tree()
    tree.edit_last("Tests/EngineTests/EngineTests.vcxproj", "$(SolutionDir)Engine;%(", "%(")
    self.assert_finding(tree, "§3", "EngineTests.vcxproj", "AdditionalIncludeDirectories", "not on the list")

  def test_definitions_differ_by_more_than_debug(self) -> None:
    tree = self.tree()
    tree.edit(self.PROJECT, "_DEBUG;%(", "_DEBUG;TRACE_FRAMES;%(")
    self.assert_finding(tree, "§3", "PreprocessorDefinitions may differ only by _DEBUG against NDEBUG", "TRACE_FRAMES")

  def test_a_setting_that_may_not_differ(self) -> None:
    tree = self.tree()
    tree.edit(self.PROJECT, "<SDLCheck>true</SDLCheck>", "<SDLCheck>false</SDLCheck>")
    self.assert_finding(tree, "§3", "ClCompile: SDLCheck is 'false' in Debug and 'true' in Release")

  def test_a_second_platform(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      '    <ProjectConfiguration Include="Release|x64">',
      '    <ProjectConfiguration Include="Debug|Win32">\n      <Configuration>Debug</Configuration>\n'
      '      <Platform>Win32</Platform>\n    </ProjectConfiguration>\n    <ProjectConfiguration Include="Release|x64">',
    )
    self.assert_finding(tree, "§3", "configurations are", "Debug|Win32")

  def test_a_second_platform_in_the_solution(self) -> None:
    tree = self.tree()
    tree.edit("Fixture.slnx", '<Platform Name="x64" />', '<Platform Name="x64" />\n    <Platform Name="x86" />')
    self.assert_finding(tree, "§3", "Fixture.slnx", "names the platform 'x86'")

  def test_the_projects_own_directory_on_the_include_path(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT, "<AdditionalIncludeDirectories>%(", "<AdditionalIncludeDirectories>$(SolutionDir)Engine;%(", count=2
    )
    self.assert_finding(tree, "§3", "include directory '$(SolutionDir)Engine' is the project's own")

  def test_a_relative_include_directory(self) -> None:
    tree = self.tree()
    tests = "Tests/EngineTests/EngineTests.vcxproj"
    tree.edit(tests, "$(SolutionDir)Engine;%(", "..\\Engine;%(", count=2)
    self.assert_finding(tree, "§3", "include directory '..\\Engine' must be another project's")

  def test_a_silenced_warning(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      "<SDLCheck>true</SDLCheck>",
      "<SDLCheck>true</SDLCheck><DisableSpecificWarnings>4100</DisableSpecificWarnings>",
      count=2,
    )
    self.assert_finding(tree, "§3", "DisableSpecificWarnings silences ['4100']")

  def test_a_switch_smuggled_through_additional_options(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      "<SDLCheck>true</SDLCheck>",
      "<SDLCheck>true</SDLCheck><AdditionalOptions>/wd4100</AdditionalOptions>",
      count=2,
    )
    self.assert_finding(tree, "§3", "AdditionalOptions carries '/wd4100'")

  def test_one_file_overriding_a_required_setting(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      '<ClCompile Include="SceneTarget.cpp" />',
      '<ClCompile Include="SceneTarget.cpp">\n      <WarningLevel>Level3</WarningLevel>\n    </ClCompile>',
    )
    self.assert_finding(tree, "§3", "SceneTarget.cpp overrides WarningLevel with 'Level3'")

  def test_a_file_in_one_configuration_only(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      '<ClCompile Include="SceneTarget.cpp" />',
      "<ClCompile Include=\"SceneTarget.cpp\" Condition=\"'$(Configuration)|$(Platform)'=='Debug|x64'\" />",
    )
    self.assert_finding(tree, "§3", "SceneTarget.cpp is part of Debug|x64; an item is in every build or in none")

  def test_a_condition_the_checker_cannot_read(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT, '<PropertyGroup Label="Globals">', "<PropertyGroup Label=\"Globals\" Condition=\"'$(Fast)'=='1'\">"
    )
    self.assert_finding(tree, "§3", "cannot read the condition")

  def test_a_repository_import(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      '  <ImportGroup Label="PropertySheets">',
      '  <Import Project="$(SolutionDir)Build\\Common.props" />\n  <ImportGroup Label="PropertySheets">',
    )
    self.assert_finding(tree, "§3", "imports '$(SolutionDir)Build\\Common.props'")

  def test_output_not_anchored_on_the_solution(self) -> None:
    tree = self.tree()
    tree.edit(
      self.PROJECT,
      "<CharacterSet>Unicode</CharacterSet>",
      "<CharacterSet>Unicode</CharacterSet><OutDir>bin\\</OutDir>",
      count=2,
    )
    self.assert_finding(tree, "§3", "OutDir is 'bin\\'")


# ── RunClangTidy ──────────────────────────────────────────────────────────────────────────────


class CompileArguments(CheckerTest):
  def test_the_command_line_mirrors_the_project(self) -> None:
    tree = self.tree()
    project = ProjectModel.load_project(tree.root, "Tests/EngineTests/EngineTests.vcxproj")
    item = next(item for item in project.items_of("ClCompile") if item.path == "SuiteSmoke.cpp")
    arguments = RunClangTidy.compile_arguments(tree.root, project, item)
    for expected in (
      "--driver-mode=cl",
      "/std:c++latest",
      "/permissive-",
      "/fp:precise",
      "/arch:AVX2",
      "/MDd",
      "/DUNICODE",
      "/D_UNICODE",
      "/D_WINDLL",
      "/D_DEBUG",
      "/I" + str(tree.root / "Engine"),
    ):
      self.assertIn(expected, arguments)
    self.assertNotIn("/DNDEBUG", arguments)
    self.assertFalse([argument for argument in arguments if argument.startswith(("/W", "/w"))], arguments)

  def test_a_restored_package_puts_its_headers_on_the_include_path(self) -> None:
    tree = self.tree()
    project = ProjectModel.load_project(tree.root, "Tests/EngineTests/EngineTests.vcxproj")
    item = next(item for item in project.items_of("ClCompile") if item.path == "SuiteSmoke.cpp")
    project.imports.append("..\\..\\packages\\Some.Package.1.2.3\\build\\native\\Some.Package.targets")
    include = tree.root / "packages" / "Some.Package.1.2.3" / "build" / "native" / "include"

    # Not restored: there is no folder to name, and naming one that does not exist would hide why a header is missing.
    self.assertNotIn("/I" + str(include.resolve()), RunClangTidy.compile_arguments(tree.root, project, item))

    include.mkdir(parents=True)
    self.assertIn("/I" + str(include.resolve()), RunClangTidy.compile_arguments(tree.root, project, item))

  def test_every_translation_unit_is_found(self) -> None:
    tree = self.tree()
    units = RunClangTidy.translation_units(tree.root, ProjectModel.list_files(tree.root))
    names = sorted(f"{project.directory}/{item.path}" for project, item in units)
    self.assertEqual(
      names,
      ["Engine/SceneTarget.cpp", "Engine/pch.cpp", "Tests/EngineTests/SuiteSmoke.cpp", "Tests/EngineTests/pch.cpp"],
    )

  def test_the_parts_are_the_whole_tree_and_share_nothing(self) -> None:
    tree = self.tree()
    units = RunClangTidy.translation_units(tree.root, ProjectModel.list_files(tree.root))
    names = [f"{project.directory}/{item.path}" for project, item in units]
    for count in (1, 2, 3, 5):
      parts = [RunClangTidy.take_shard(units, (index, count)) for index in range(1, count + 1)]
      dealt = [f"{project.directory}/{item.path}" for part in parts for project, item in part]
      self.assertEqual(sorted(dealt), sorted(names), f"{count} part(s)")

  def test_a_part_that_does_not_exist(self) -> None:
    self.assertEqual(RunClangTidy.parse_shard("2/2"), (2, 2))
    for text in ("0/2", "3/2", "1/0", "2", "a/b"):
      with self.assertRaises(argparse.ArgumentTypeError, msg=text):
        RunClangTidy.parse_shard(text)


def _clang_tidy() -> str | None:
  executable = shutil.which("clang-tidy")
  version = RunClangTidy.tool_version(executable) if executable else None
  # /.clang-tidy uses ExcludeHeaderFilterRegex, which clang-tidy reads from version 19 on.
  return executable if version and int(version.split(".")[0]) >= 19 else None


@unittest.skipUnless(_clang_tidy(), "clang-tidy 19 or newer is not installed")
class ClangTidy(CheckerTest):
  def tree(self, with_projects: bool = True) -> Tree:
    tree = super().tree(with_projects)
    if os.name == "nt":
      # On Windows, prove that the SDK and the CRT are found through INCLUDE.
      tree.write("Engine/pch.h", "#pragma once\n\n#include <windows.h>\n\n#include <cstdint>\n")
    return tree

  def test_a_clean_tree(self) -> None:
    result = self.tree().run("RunClangTidy.py")
    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
    self.assertIn("4 translation unit(s)", result.stdout)

  def test_a_naming_violation_in_a_source_file(self) -> None:
    tree = self.tree()
    tree.edit(
      "Engine/SceneTarget.cpp",
      "} // namespace Engine",
      "int Doubled(int value)\n{\n  return value * 2;\n}\n\n} // namespace Engine",
    )
    result = tree.run("RunClangTidy.py")
    self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
    self.assertIn("readability-identifier-naming", result.stdout)
    self.assertIn("Engine/SceneTarget.cpp", result.stdout)

  def test_a_naming_violation_in_a_header_of_another_project(self) -> None:
    tree = self.tree()
    tree.edit("Engine/SceneTarget.h", "int m_widthPixels = 0;", "int m_widthPixels = 0;\n  int heightPixels = 0;")
    result = tree.run("RunClangTidy.py", "Tests/EngineTests/SuiteSmoke.cpp")
    self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
    self.assertIn("heightPixels", result.stdout)

  def test_an_unknown_file(self) -> None:
    result = self.tree().run("RunClangTidy.py", "Engine/Missing.cpp")
    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)


# ── CheckFormat ───────────────────────────────────────────────────────────────────────────────

CLANG_FORMAT = shutil.which("clang-format-18") or shutil.which("clang-format")


@unittest.skipUnless(CLANG_FORMAT, "clang-format is not installed")
class Format(CheckerTest):
  def format(self, tree: Tree, *arguments: str) -> subprocess.CompletedProcess[str]:
    return tree.run("CheckFormat.py", "--clang-format", str(CLANG_FORMAT), *arguments)

  def test_a_formatted_tree(self) -> None:
    result = self.format(self.tree())
    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
    self.assertIn("7 file(s)", result.stdout)

  def test_an_unformatted_file_is_reported_and_fixed(self) -> None:
    tree = self.tree()
    tree.edit("Engine/SceneTarget.cpp", "  return m_widthPixels;", "return   m_widthPixels;")
    result = self.format(tree)
    self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
    self.assertRegex(result.stdout, r"Engine/SceneTarget\.cpp:\d+: not formatted")

    result = self.format(tree, "--fix")
    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
    self.assertEqual(tree.read("Engine/SceneTarget.cpp"), SCENE_TARGET_CPP)
    self.assertEqual(self.format(tree).returncode, 0)

  def test_generated_shader_headers_are_skipped(self) -> None:
    tree = self.tree()
    tree.write("Engine/CompiledShader/SceneVS.h", "const unsigned   char g_SceneVS[]={0};\n")
    self.assertEqual(self.format(tree).returncode, 0)

  def test_generated_projection_headers_are_skipped(self) -> None:
    tree = self.tree()
    tree.write("Engine/Generated Files/winrt/base.h", "struct   IClosable ;\n")
    self.assertEqual(self.format(tree).returncode, 0)

  def test_a_missing_binary(self) -> None:
    result = self.tree().run("CheckFormat.py", "--clang-format", "clang-format-that-is-not-installed")
    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)


if __name__ == "__main__":
  unittest.main(verbosity=2)
