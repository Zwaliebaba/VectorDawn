#pragma once

#include <CppUnitTest.h>

#include "RunnerRig.h"
#include "SoldierRig.h"

#include <filesystem>
#include <system_error>

namespace GameAppTests
{

[[nodiscard]] inline std::filesystem::path FindGameAssetRoot()
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(std::filesystem::current_path(), ignored);
  while (!at.empty())
  {
    const std::filesystem::path candidate = at / "VectorDawn";
    if (std::filesystem::is_regular_file(candidate / "Assets/Models/soldier.cmo", ignored))
    {
      return candidate;
    }
    const std::filesystem::path above = at.parent_path();
    if (above == at)
    {
      break;
    }
    at = above;
  }
  return {};
}

/// The real soldier and rifle, read once from Assets/Models for every test that needs them.
[[nodiscard]] inline const Game::SoldierRig& TestRig()
{
  static const Game::SoldierRig RIG = []
  {
    const std::filesystem::path directory = Game::FindSoldierModelDirectory(FindGameAssetRoot());
    Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsFalse(directory.empty(),
                                                                   L"Assets/Models was not found above the working directory.");
    Game::SoldierRig rig;
    Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue(Game::SoldierRig::Load(directory, rig),
                                                                  L"The soldier and rifle models did not load.");
    return rig;
  }();
  return RIG;
}

/// The real runner, read once from Assets/Models for every test that needs it.
[[nodiscard]] inline const Game::RunnerRig& TestRunnerRig()
{
  static const Game::RunnerRig RIG = []
  {
    const std::filesystem::path directory = Game::FindSoldierModelDirectory(FindGameAssetRoot());
    Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsFalse(directory.empty(),
                                                                   L"Assets/Models was not found above the working directory.");
    Game::RunnerRig rig;
    Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue(Game::RunnerRig::Load(directory, rig), L"The runner model did not load.");
    return rig;
  }();
  return RIG;
}

} // namespace GameAppTests
