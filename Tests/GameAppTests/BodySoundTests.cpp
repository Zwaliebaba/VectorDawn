#include "pch.h"

#include "BodySound.h"

#include <cstddef>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 7;
constexpr Game::SoldierId FOE = 9;
// Ears at the middle of the world.
constexpr Neuron::SoundListener LISTENER{};
// A sixtieth of a second at a soldier's run.
constexpr float RUN_STEP_METERS = 5.5f / 60.0f;

[[nodiscard]] Game::SoldierView BodyAt(Game::SoldierId _id, float _x, float _z, Game::BodyKind _kind = Game::BodyKind::Soldier)
{
  Game::SoldierView view;
  view.id = _id;
  view.feet = {_x, 0.0f, _z};
  view.platingPoints = 100.0f;
  view.kind = _kind;
  return view;
}

[[nodiscard]] std::vector<Game::SoundCue> Follow(Game::BodySounds& _sounds, const std::vector<Game::SoldierView>& _bodies)
{
  std::vector<Game::SoundCue> cues;
  _sounds.Follow(_bodies, PLAYER, LISTENER, Game::SoundTable{}, cues);
  return cues;
}

// Every cue of walking `_body` along +X for `_meters`, a little each frame.
[[nodiscard]] std::vector<Game::SoundCue> Walk(Game::BodySounds& _sounds, Game::SoldierView _body, float _meters,
                                               float _stepMeters = RUN_STEP_METERS)
{
  std::vector<Game::SoundCue> all;
  const float startX = _body.feet.x;
  (void)Follow(_sounds, {_body});
  const int frames = static_cast<int>(_meters / _stepMeters);
  for (int frame = 1; frame <= frames; ++frame)
  {
    _body.feet.x = startX + static_cast<float>(frame) * _stepMeters;
    for (const Game::SoundCue& cue : Follow(_sounds, {_body}))
    {
      all.push_back(cue);
    }
  }
  return all;
}

} // namespace

TEST_CLASS(BodySoundTests)
{
public:
  TEST_METHOD(ABodyThatStandsStillOrIsSeenForTheFirstTimeMakesNoSound)
  {
    Game::BodySounds sounds;
    Game::SoldierView foe = BodyAt(FOE, 5.0f, 5.0f);
    foe.dashing = true;
    foe.windUp = 0.5f;
    Assert::IsTrue(Follow(sounds, {foe}).empty());
    foe.dashing = false;
    foe.windUp = 0.0f;
    for (int frame = 0; frame < 100; ++frame)
    {
      Assert::IsTrue(Follow(sounds, {foe}).empty());
    }
  }

  TEST_METHOD(AFootLandsOnceForEveryStride)
  {
    Game::BodySounds sounds;
    const std::vector<Game::SoundCue> cues = Walk(sounds, BodyAt(FOE, 0.0f, 5.0f), 9.2f);
    // 9.2 meters at a stride of 1.5: six feet.
    Assert::AreEqual(std::size_t{6}, cues.size());
    for (const Game::SoundCue& cue : cues)
    {
      Assert::IsTrue(cue.sound == Game::SoundUse::Footstep && cue.placed);
      Assert::AreEqual(Game::OTHER_FOOTSTEP_VOLUME, cue.emitter.volume);
      Assert::AreEqual(Game::FOOTSTEP_FALLOFF.silentMeters, cue.emitter.falloff.silentMeters);
    }
    // Each from where the body then was.
    Assert::IsTrue(cues[0].emitter.positionMeters.x >= 1.5f && cues[0].emitter.positionMeters.x < 1.7f);
    Assert::IsTrue(cues[5].emitter.positionMeters.x >= 9.0f);
  }

  TEST_METHOD(ThePlayersOwnFeetAreFlatAndQuiet)
  {
    Game::BodySounds sounds;
    const std::vector<Game::SoundCue> cues = Walk(sounds, BodyAt(PLAYER, 0.0f, 0.0f), 3.2f);
    Assert::AreEqual(std::size_t{2}, cues.size());
    Assert::IsTrue(cues[0].sound == Game::SoundUse::Footstep && !cues[0].placed);
    Assert::AreEqual(Game::OWN_FOOTSTEP_VOLUME, cues[0].flat.volume);
  }

  TEST_METHOD(ARunnerHasItsOwnFeetAndAShorterStride)
  {
    Game::BodySounds sounds;
    const std::vector<Game::SoundCue> cues = Walk(sounds, BodyAt(FOE, 0.0f, 5.0f, Game::BodyKind::Runner), 9.2f);
    Assert::AreEqual(std::size_t{8}, cues.size());
    Assert::IsTrue(cues[0].sound == Game::SoundUse::RunnerStep);
  }

  TEST_METHOD(FeetTooFarOffToBeHeardAreNotCues)
  {
    Game::BodySounds sounds;
    Assert::IsTrue(Walk(sounds, BodyAt(FOE, 100.0f, 0.0f), 6.0f).empty());
  }

  TEST_METHOD(ADashIsHeardOnceWhenItStartsAndNoFootLandsInIt)
  {
    Game::BodySounds sounds;
    Game::SoldierView foe = BodyAt(FOE, 0.0f, 5.0f);
    (void)Follow(sounds, {foe});
    foe.dashing = true;
    std::size_t dashes = 0;
    std::size_t others = 0;
    for (int frame = 0; frame < 16; ++frame)
    {
      foe.feet.x += 22.5f / 60.0f;
      for (const Game::SoundCue& cue : Follow(sounds, {foe}))
      {
        dashes += cue.sound == Game::SoundUse::Dash ? 1U : 0U;
        others += cue.sound == Game::SoundUse::Dash ? 0U : 1U;
      }
    }
    Assert::AreEqual(std::size_t{1}, dashes);
    Assert::AreEqual(std::size_t{0}, others);
    // A second dash is heard again.
    foe.dashing = false;
    (void)Follow(sounds, {foe});
    foe.dashing = true;
    const std::vector<Game::SoundCue> again = Follow(sounds, {foe});
    Assert::IsTrue(again.size() == 1 && again[0].sound == Game::SoundUse::Dash && again[0].placed);
  }

  TEST_METHOD(ThePlayersOwnDashIsFlat)
  {
    Game::BodySounds sounds;
    Game::SoldierView own = BodyAt(PLAYER, 0.0f, 0.0f);
    (void)Follow(sounds, {own});
    own.dashing = true;
    const std::vector<Game::SoundCue> cues = Follow(sounds, {own});
    Assert::IsTrue(cues.size() == 1 && cues[0].sound == Game::SoundUse::Dash && !cues[0].placed);
    Assert::AreEqual(Game::OWN_DASH_VOLUME, cues[0].flat.volume);
  }

  TEST_METHOD(ARunnerDrawingBackIsHeardOnceFromWhereItStandsAndWinsAVoice)
  {
    Game::BodySounds sounds;
    Game::SoldierView runner = BodyAt(FOE, 3.0f, 4.0f, Game::BodyKind::Runner);
    (void)Follow(sounds, {runner});
    std::size_t warnings = 0;
    for (int frame = 1; frame <= 20; ++frame)
    {
      runner.windUp = static_cast<float>(frame) / 20.0f;
      for (const Game::SoundCue& cue : Follow(sounds, {runner}))
      {
        Assert::IsTrue(cue.sound == Game::SoundUse::RunnerWindUp && cue.placed);
        Assert::AreEqual(3.0f, cue.emitter.positionMeters.x);
        Assert::IsTrue(cue.emitter.priority == Game::FALL_PRIORITY);
        ++warnings;
      }
    }
    Assert::AreEqual(std::size_t{1}, warnings);
    // The next blow warns again.
    runner.windUp = 0.0f;
    (void)Follow(sounds, {runner});
    runner.windUp = 0.1f;
    Assert::AreEqual(std::size_t{1}, Follow(sounds, {runner}).size());
  }

  TEST_METHOD(AFallenBodyMakesNoSound)
  {
    Game::BodySounds sounds;
    Game::SoldierView fallen = BodyAt(FOE, 0.0f, 5.0f);
    fallen.platingPoints = 0.0f;
    Assert::IsTrue(Walk(sounds, fallen, 6.0f).empty());
    (void)Follow(sounds, {fallen});
    fallen.dashing = true;
    fallen.windUp = 0.5f;
    Assert::IsTrue(Follow(sounds, {fallen}).empty());
  }

  TEST_METHOD(ABodyThatIsPutSomewhereElseDidNotWalkThere)
  {
    Game::BodySounds sounds;
    Game::SoldierView foe = BodyAt(FOE, 0.0f, 5.0f);
    (void)Follow(sounds, {foe});
    foe.feet.x = 1.4f;
    Assert::IsTrue(Follow(sounds, {foe}).empty());
    foe.feet.x = 12.0f; // stood up somewhere else
    Assert::IsTrue(Follow(sounds, {foe}).empty());
    // And the stride starts over there.
    foe.feet.x = 12.2f;
    Assert::IsTrue(Follow(sounds, {foe}).empty());
  }

  TEST_METHOD(NoFootLandsWhileABodyIsInTheAir)
  {
    Game::BodySounds sounds;
    Game::SoldierView foe = BodyAt(FOE, 0.0f, 5.0f);
    (void)Follow(sounds, {foe});
    for (int frame = 0; frame < 60; ++frame)
    {
      foe.feet.x += RUN_STEP_METERS;
      foe.feet.y += 0.2f; // rising faster than it goes forward
      Assert::IsTrue(Follow(sounds, {foe}).empty());
    }
  }

  TEST_METHOD(ABodyThatWasGoneStartsOver)
  {
    Game::BodySounds sounds;
    Game::SoldierView foe = BodyAt(FOE, 0.0f, 5.0f);
    (void)Follow(sounds, {foe});
    foe.feet.x = 1.4f;
    (void)Follow(sounds, {foe});
    (void)Follow(sounds, {}); // out of sight for a frame
    foe.feet.x = 1.6f;
    Assert::IsTrue(Follow(sounds, {foe}).empty());
  }

  TEST_METHOD(TheTablesVolumeAndDistanceReachTheFeet)
  {
    Game::SoundTable table;
    table.Of(Game::SoundUse::Footstep).volume = 0.5f;
    table.Of(Game::SoundUse::Footstep).falloff = {.fullMeters = 1.0f, .silentMeters = 500.0f};
    Game::BodySounds sounds;
    Game::SoldierView foe = BodyAt(FOE, 100.0f, 0.0f);
    std::vector<Game::SoundCue> cues;
    sounds.Follow(std::vector<Game::SoldierView>{foe}, PLAYER, LISTENER, table, cues);
    foe.feet.x += 1.6f;
    sounds.Follow(std::vector<Game::SoldierView>{foe}, PLAYER, LISTENER, table, cues);
    Assert::AreEqual(std::size_t{1}, cues.size());
    Assert::AreEqual(Game::OTHER_FOOTSTEP_VOLUME * 0.5f, cues[0].emitter.volume, 1.0e-6f);
    Assert::AreEqual(500.0f, cues[0].emitter.falloff.silentMeters);
  }
};

} // namespace GameAppTests
