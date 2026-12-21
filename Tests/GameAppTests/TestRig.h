#pragma once

#include <CppUnitTest.h>

#include "SoldierRig.h"

#include <filesystem>

namespace GameAppTests
{

/// The real soldier and rifle, read once from Design/Art/Model for every test that needs them. The tests
/// run from somewhere inside the repository, so the models are found by walking up from there.
[[nodiscard]] inline const Game::SoldierRig& TestRig()
{
  static const Game::SoldierRig RIG = []
  {
    const std::filesystem::path directory = Game::FindSoldierModelDirectory(std::filesystem::current_path());
    Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsFalse(directory.empty(),
                                                                   L"Design/Art/Model was not found above the working directory.");
    Game::SoldierRig rig;
    Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue(Game::SoldierRig::Load(directory, rig),
                                                                  L"The soldier and rifle models did not load.");
    return rig;
  }();
  return RIG;
}

} // namespace GameAppTests
