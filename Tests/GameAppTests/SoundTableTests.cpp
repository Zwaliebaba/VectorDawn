#include "pch.h"

#include "BoltSound.h"
#include "SoundCue.h"
#include "SoundTable.h"
#include "TestRig.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

struct Read
{
  Game::SoundTable table;
  std::vector<std::string> problems;
};

[[nodiscard]] Read ReadTable(const std::string& _json)
{
  Read read;
  read.table = Game::ReadSoundTable(_json, read.problems);
  return read;
}

[[nodiscard]] std::string TableOf(const std::string& _sounds)
{
  return R"({"version": 1, "sounds": {)" + _sounds + "}}";
}

[[nodiscard]] bool IsAsTheCodeHasIt(const Game::SoundTable& _table)
{
  const Game::SoundTable code;
  for (std::size_t index = 0; index < Game::SOUND_USE_COUNT; ++index)
  {
    const auto use = static_cast<Game::SoundUse>(index);
    const Game::SoundSetting& a = _table.Of(use);
    const Game::SoundSetting& b = code.Of(use);
    if (a.files != b.files || a.volume != b.volume || a.pitch != b.pitch || a.pitchSpread != b.pitchSpread ||
        a.falloff.fullMeters != b.falloff.fullMeters || a.falloff.silentMeters != b.falloff.silentMeters)
    {
      return false;
    }
  }
  return true;
}

} // namespace

TEST_CLASS(SoundTableTests)
{
public:
  TEST_METHOD(WithoutATableEverySoundIsMadeInCodeAtTheDistancesOfTheCode)
  {
    const Game::SoundTable table;
    for (std::size_t index = 0; index < Game::SOUND_USE_COUNT; ++index)
    {
      const Game::SoundSetting& setting = table.Of(static_cast<Game::SoundUse>(index));
      Assert::IsTrue(setting.files.empty());
      Assert::AreEqual(1.0f, setting.volume);
      Assert::AreEqual(1.0f, setting.pitch);
      Assert::AreEqual(0.0f, setting.pitchSpread);
    }
    Assert::AreEqual(Game::SHOT_FALLOFF.silentMeters, table.Of(Game::SoundUse::AutorifleShot).falloff.silentMeters);
    Assert::AreEqual(Game::HIT_FALLOFF.silentMeters, table.Of(Game::SoundUse::HitShield).falloff.silentMeters);
    Assert::AreEqual(Game::FALL_FALLOFF.fullMeters, table.Of(Game::SoundUse::Death).falloff.fullMeters);
    Assert::AreEqual(Game::BOLT_HUM_FALLOFF.silentMeters, table.Of(Game::SoundUse::BoltHum).falloff.silentMeters);
    Assert::AreEqual(Game::BOLT_STRIKE_FALLOFF.silentMeters, table.Of(Game::SoundUse::BoltStrike).falloff.silentMeters);
  }

  TEST_METHOD(EveryUseHasANameOfItsOwn)
  {
    for (std::size_t first = 0; first < Game::SOUND_USE_COUNT; ++first)
    {
      Assert::IsFalse(Game::NameOf(static_cast<Game::SoundUse>(first)).empty());
      for (std::size_t second = first + 1; second < Game::SOUND_USE_COUNT; ++second)
      {
        Assert::IsTrue(Game::NameOf(static_cast<Game::SoundUse>(first)) != Game::NameOf(static_cast<Game::SoundUse>(second)));
      }
    }
    Assert::IsTrue(Game::NameOf(static_cast<Game::SoundUse>(Game::SOUND_USE_COUNT)).empty());
  }

  TEST_METHOD(ASettingIsReadForTheUseItNames)
  {
    const Read read = ReadTable(TableOf(
      R"("Death": {"files": ["a.wav", "b-2.wav"], "volume": 0.5, "pitch": 1.2, "pitchSpread": 0.1, "fullMeters": 10, "silentMeters": 90, "note": "x"})"));
    Assert::IsTrue(read.problems.empty());
    const Game::SoundSetting& death = read.table.Of(Game::SoundUse::Death);
    Assert::IsTrue(death.files == std::vector<std::string>{"a.wav", "b-2.wav"});
    Assert::AreEqual(0.5f, death.volume);
    Assert::AreEqual(1.2f, death.pitch);
    Assert::AreEqual(0.1f, death.pitchSpread);
    Assert::AreEqual(10.0f, death.falloff.fullMeters);
    Assert::AreEqual(90.0f, death.falloff.silentMeters);
    // What the table does not name stays as the code has it.
    Assert::IsTrue(read.table.Of(Game::SoundUse::ShieldBreak).files.empty());
    Assert::AreEqual(Game::FALL_FALLOFF.silentMeters, read.table.Of(Game::SoundUse::ShieldBreak).falloff.silentMeters);
  }

  TEST_METHOD(WhatLeavesOutANumberKeepsTheOneOfTheCode)
  {
    const Read read = ReadTable(TableOf(R"("HitShield": {"files": ["a.wav"]})"));
    Assert::IsTrue(read.problems.empty());
    Assert::AreEqual(1.0f, read.table.Of(Game::SoundUse::HitShield).volume);
    Assert::AreEqual(Game::HIT_FALLOFF.silentMeters, read.table.Of(Game::SoundUse::HitShield).falloff.silentMeters);
  }

  TEST_METHOD(ATextThatIsNotJsonOrOfAnotherVersionLeavesTheCodesTable)
  {
    for (const char* const text :
         {"", "{", "[]", R"({"sounds": {"Death": {"volume": 0.1}}})", R"({"version": 2, "sounds": {"Death": {"volume": 0.1}}})",
          R"({"version": 1})", R"({"version": 1, "sounds": []})"})
    {
      const Read read = ReadTable(text);
      Assert::AreEqual(std::size_t{1}, read.problems.size());
      Assert::IsTrue(IsAsTheCodeHasIt(read.table));
    }
  }

  TEST_METHOD(ANumberOutsideItsRangeIsPutRightAndSaid)
  {
    const Read read = ReadTable(TableOf(R"("Death": {"volume": 9, "pitch": 0.1, "pitchSpread": 3})"));
    Assert::AreEqual(std::size_t{3}, read.problems.size());
    Assert::AreEqual(Game::MOST_SOUND_VOLUME, read.table.Of(Game::SoundUse::Death).volume);
    Assert::AreEqual(Game::LOWEST_SET_PITCH, read.table.Of(Game::SoundUse::Death).pitch);
    Assert::AreEqual(Game::MOST_PITCH_SPREAD, read.table.Of(Game::SoundUse::Death).pitchSpread);
  }

  TEST_METHOD(WhatIsWrongIsSaidAndTheRestIsStillRead)
  {
    const Read read =
      ReadTable(TableOf(R"("Deth": {"volume": 0.2}, "Death": {"volume": "loud", "loop": true, "pitch": 1.5}, "Death": {"pitch": 0.7},
                                           "HitShield": 4, "BoltHum": {"files": "a.wav"})"));
    // An unknown sound, a volume that is no number, an unknown setting, a sound twice, a setting that is no object, files that are no list.
    Assert::AreEqual(std::size_t{6}, read.problems.size());
    Assert::AreEqual(1.0f, read.table.Of(Game::SoundUse::Death).volume);
    Assert::AreEqual(1.5f, read.table.Of(Game::SoundUse::Death).pitch);
    for (const std::string& problem : read.problems)
    {
      Assert::IsTrue(problem.starts_with("sounds.json: "));
    }
  }

  TEST_METHOD(AFileNameThatLeadsOutOfTheFolderIsNotTaken)
  {
    const Read read = ReadTable(
      TableOf(R"("Death": {"files": ["../secret.wav", "sub/a.wav", "C:\\a.wav", "a.txt", ".wav", "a b.wav", 7, "..wav", "good.wav"]})"));
    Assert::IsTrue(read.table.Of(Game::SoundUse::Death).files == std::vector<std::string>{"good.wav"});
    Assert::AreEqual(std::size_t{8}, read.problems.size());
  }

  TEST_METHOD(NoMoreFilesAreTakenThanAreRead)
  {
    std::string files;
    for (std::size_t index = 0; index < Game::MOST_SOUND_FILES + 3; ++index)
    {
      files += (index == 0 ? "\"f" : ", \"f") + std::to_string(index) + ".wav\"";
    }
    const Read read = ReadTable(TableOf("\"Death\": {\"files\": [" + files + "]}"));
    Assert::AreEqual(Game::MOST_SOUND_FILES, read.table.Of(Game::SoundUse::Death).files.size());
    Assert::AreEqual(std::size_t{1}, read.problems.size());
  }

  TEST_METHOD(ASoundThatWouldCarryNowhereKeepsTheDistancesOfTheCode)
  {
    const Read read = ReadTable(TableOf(R"("Death": {"fullMeters": 50, "silentMeters": 50}, "Music": {"volume": 0.4})"));
    Assert::AreEqual(std::size_t{1}, read.problems.size());
    Assert::AreEqual(Game::FALL_FALLOFF.fullMeters, read.table.Of(Game::SoundUse::Death).falloff.fullMeters);
    Assert::AreEqual(Game::FALL_FALLOFF.silentMeters, read.table.Of(Game::SoundUse::Death).falloff.silentMeters);
    Assert::AreEqual(0.4f, read.table.Of(Game::SoundUse::Music).volume);
  }

  TEST_METHOD(TheNextFileIsNeverTheLastOneWhileThereIsAnother)
  {
    for (std::size_t count = 2; count <= Game::MOST_SOUND_FILES; ++count)
    {
      std::vector<bool> picked(count, false);
      std::size_t last = count; // nothing yet
      std::minstd_rand dice(static_cast<std::uint32_t>(count));
      for (int turn = 0; turn < 400; ++turn)
      {
        const std::size_t next = Game::NextVariant(count, last, static_cast<std::uint32_t>(dice()));
        Assert::IsTrue(next < count && next != last);
        picked[next] = true;
        last = next;
      }
      for (const bool was : picked)
      {
        Assert::IsTrue(was);
      }
    }
    Assert::AreEqual(std::size_t{0}, Game::NextVariant(1, 0, 5));
    Assert::AreEqual(std::size_t{0}, Game::NextVariant(0, 0, 5));
  }

  TEST_METHOD(TheTablesVolumePitchAndDistanceReachTheCues)
  {
    Game::SoundTable table;
    Game::SoundSetting& shot = table.Of(Game::SoundUse::AutorifleShot);
    shot.volume = 0.5f;
    shot.pitch = 1.25f;
    shot.falloff = {.fullMeters = 2.0f, .silentMeters = 20.0f};
    const Game::CombatEvent own{.kind = Game::CombatEventKind::Fired, .source = 7, .target = 7, .weapon = Game::WeaponKind::Autorifle};
    Game::CombatEvent other = own;
    other.source = 9;
    other.position = {0.0f, 0.0f, 10.0f};
    Game::CombatEvent far = other;
    far.position = {0.0f, 0.0f, 30.0f}; // within the code's distance, beyond the table's
    std::vector<Game::SoundCue> cues;
    Game::CuesOf(std::vector<Game::CombatEvent>{own, other, far}, 7, Neuron::SoundListener{}, table, cues);
    Assert::AreEqual(std::size_t{2}, cues.size());
    Assert::AreEqual(Game::OWN_SHOT_VOLUME * 0.5f, cues[0].flat.volume, 1.0e-6f);
    Assert::AreEqual(1.25f, cues[0].flat.pitch, 1.0e-6f);
    Assert::IsTrue(cues[1].placed);
    Assert::AreEqual(Game::OTHER_SHOT_VOLUME * 0.5f, cues[1].emitter.volume, 1.0e-6f);
    Assert::AreEqual(1.25f, cues[1].emitter.pitch, 1.0e-6f);
    Assert::AreEqual(20.0f, cues[1].emitter.falloff.silentMeters);
  }

  TEST_METHOD(AHitSoundsOfTheLayerItMet)
  {
    Game::CombatEvent hit{.kind = Game::CombatEventKind::Hit, .source = 7, .target = 9};
    std::vector<Game::SoundCue> cues;
    Game::CuesOf(std::vector<Game::CombatEvent>{hit}, 7, Neuron::SoundListener{}, Game::SoundTable{}, cues);
    Assert::IsTrue(cues.size() == 1 && cues[0].sound == Game::SoundUse::HitPlating);
    hit.onShield = true;
    Game::CuesOf(std::vector<Game::CombatEvent>{hit}, 7, Neuron::SoundListener{}, Game::SoundTable{}, cues);
    Assert::IsTrue(cues.size() == 1 && cues[0].sound == Game::SoundUse::HitShield);
  }

  TEST_METHOD(TheMusicFadesOutFasterThanItComesBackAndStaysInsideItsRange)
  {
    Assert::AreEqual(0.0f, Game::MusicLevelAfter(0.0f, false, 1.0f));
    Assert::AreEqual(1.0f, Game::MusicLevelAfter(1.0f, true, 1.0f));
    Assert::AreEqual(0.0f, Game::MusicLevelAfter(1.0f, false, Game::MUSIC_OUT_SECONDS), 1.0e-6f);
    Assert::AreEqual(1.0f, Game::MusicLevelAfter(0.0f, true, Game::MUSIC_IN_SECONDS), 1.0e-6f);
    Assert::IsTrue(Game::MusicLevelAfter(0.5f, true, 0.1f) > 0.5f && Game::MusicLevelAfter(0.5f, false, 0.1f) < 0.5f);
    Assert::IsTrue(Game::MUSIC_OUT_SECONDS < Game::MUSIC_IN_SECONDS);
  }

  TEST_METHOD(ItIsCalmOnceNothingOfAFightHasHappenedForAWhile)
  {
    Assert::IsFalse(Game::IsCalmAfter(0.0f));
    Assert::IsFalse(Game::IsCalmAfter(Game::MUSIC_CALM_AFTER_SECONDS - 0.1f));
    Assert::IsTrue(Game::IsCalmAfter(Game::MUSIC_CALM_AFTER_SECONDS));
  }

  // The table that ships, read from where the repository keeps it. The test is run from somewhere under the repository.
  TEST_METHOD(TheTableThatShipsHasNothingWrongAndEveryFileItNamesIsThere)
  {
    const std::filesystem::path directory = Game::FindSoundDirectory(FindGameAssetRoot());
    Assert::IsFalse(directory.empty());
    std::vector<std::string> problems;
    const Game::SoundTable table = Game::LoadSoundTable(directory, problems);
    Assert::IsTrue(problems.empty());
    for (std::size_t index = 0; index < Game::SOUND_USE_COUNT; ++index)
    {
      const Game::SoundSetting& setting = table.Of(static_cast<Game::SoundUse>(index));
      Assert::IsFalse(setting.files.empty());
      for (const std::string& file : setting.files)
      {
        Assert::IsTrue(std::filesystem::is_regular_file(directory / file));
      }
    }
  }
};

} // namespace GameAppTests
