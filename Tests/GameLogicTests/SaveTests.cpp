#include "pch.h"

#include "Save.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

// A file of its own for a test, in a folder that may not be there yet.
std::filesystem::path PathFor(const char* _name)
{
  return std::filesystem::temp_directory_path() / "VectorDawnTests" / "Save" / _name;
}

void Remove(const std::filesystem::path& _path)
{
  std::error_code failed;
  std::filesystem::remove(_path, failed);
}

} // namespace

TEST_CLASS(SaveTests)
{
public:
  TEST_METHOD(ASaveSurvivesItsText)
  {
    const Game::Save save{.money = 4294967295U};
    Assert::IsTrue(Game::ParseSave(Game::WriteSaveText(save)) == save);
    Assert::IsTrue(Game::WriteSaveText({.money = 300}) == "VectorDawn save 1\nmoney 300\n");
  }

  TEST_METHOD(TextThatIsNoSaveKeepsNothing)
  {
    Assert::IsTrue(Game::ParseSave("") == Game::Save{});
    Assert::IsTrue(Game::ParseSave("money 500\n") == Game::Save{});
    Assert::IsTrue(Game::ParseSave("VectorDawn save 2\nmoney 500\n") == Game::Save{});
  }

  TEST_METHOD(MoneyThatIsNoNumberIsNotBelieved)
  {
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\nmoney -5\n") == Game::Save{});
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\nmoney 12x\n") == Game::Save{});
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\nmoney 99999999999\n") == Game::Save{});
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\nmoney \n") == Game::Save{});
  }

  TEST_METHOD(LinesItDoesNotKnowAndWindowsLineEndsArePassedOver)
  {
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\r\nrank 4\r\nmodule cloak\r\nmoney 800\r\n") == Game::Save{.money = 800});
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\nmoney 800") == Game::Save{.money = 800});
  }

  TEST_METHOD(ASaveSurvivesItsFileAndReplacesTheOldOne)
  {
    const std::filesystem::path path = PathFor("Kept.save");
    Remove(path);
    Assert::IsTrue(Game::WriteSave(path, {.money = 300}));
    Assert::IsTrue(Game::ReadSave(path) == Game::Save{.money = 300});
    Assert::IsTrue(Game::WriteSave(path, {.money = 1100}));
    Assert::IsTrue(Game::ReadSave(path) == Game::Save{.money = 1100});
    // Nothing is left beside it.
    std::filesystem::path beside = path;
    beside += ".new";
    Assert::IsFalse(std::filesystem::exists(beside));
    Remove(path);
  }

  TEST_METHOD(NoFileIsAPlayerWhoKeptNothing)
  {
    const std::filesystem::path path = PathFor("Never.save");
    Remove(path);
    Assert::IsTrue(Game::ReadSave(path) == Game::Save{});
  }

  TEST_METHOD(AFileTooLargeToBeASaveIsNotRead)
  {
    const std::filesystem::path path = PathFor("Large.save");
    Assert::IsTrue(Game::WriteSave(path, {.money = 300}));
    {
      std::ofstream file(path, std::ios::binary | std::ios::app);
      file << std::string(8000, '\n');
    }
    Assert::IsTrue(Game::ReadSave(path) == Game::Save{});
    Remove(path);
  }

  TEST_METHOD(TheModulesThatWereBoughtAreKeptByName)
  {
    const Game::Save both{.money = 50, .modules = Game::EVERY_MODULE};
    Assert::IsTrue(Game::WriteSaveText(both) == "VectorDawn save 1\nmoney 50\nmodule overcharge\nmodule jumpjet\n");
    Assert::IsTrue(Game::ParseSave(Game::WriteSaveText(both)) == both);

    const Game::Save jet{.money = 0, .modules = Game::ModuleBit(Game::ModuleKind::JumpJet)};
    Assert::IsTrue(Game::ParseSave(Game::WriteSaveText(jet)) == jet);
    // Said twice, with a Windows line end, or with something after the name that is not the name.
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\r\nmodule jumpjet\r\nmodule jumpjet\r\nmodule overcharged\r\n") == jet);
  }

  TEST_METHOD(TheTripsThroughTheGateAreKeptAndASaveWithoutThemHasTheFirst)
  {
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\nmoney 50\n").gateTrips == Game::FIRST_GATE_TRIPS);
    const Game::Save spent{.money = 50, .gateTrips = 0, .nextIsland = 1};
    Assert::IsTrue(Game::WriteSaveText(spent) == "VectorDawn save 1\nmoney 50\ngatetrips 0\nnextisland 1\n");
    Assert::IsTrue(Game::ParseSave(Game::WriteSaveText(spent)) == spent);
    // From when there was one island: whoever has spent or earned a trip goes to the second one next.
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\nmoney 50\ngatetrips 0\n") == spent);
    const Game::Save around{.gateTrips = Game::FIRST_GATE_TRIPS, .nextIsland = 1};
    Assert::IsTrue(Game::ParseSave(Game::WriteSaveText(around)) == around);
    const Game::Save first{.gateTrips = 3, .nextIsland = 0};
    Assert::IsTrue(Game::ParseSave(Game::WriteSaveText(first)) == first);
    // More than can be saved up, or no number, is not believed.
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\ngatetrips 200\n") == Game::Save{});
    Assert::IsTrue(Game::ParseSave("VectorDawn save 1\ngatetrips two\n") == Game::Save{});
  }
};

} // namespace GameLogicTests
