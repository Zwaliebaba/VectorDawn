#include "pch.h"

#include "SoundCue.h"

#include <cstddef>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 7;
constexpr Game::SoldierId FOE = 9;
constexpr Game::SoldierId OTHER_FOE = 11;
constexpr float QUARTER_TURN_RADIANS = 1.57079633f;

// The player at the middle of the world, looking along +Z.
constexpr Game::SoundListener LISTENER{.own = PLAYER};

[[nodiscard]] Game::CombatEvent EventOf(Game::CombatEventKind _kind, Game::SoldierId _source, Game::SoldierId _target,
                                        const DirectX::XMFLOAT3& _position = {})
{
  return {.kind = _kind, .source = _source, .target = _target, .position = _position};
}

[[nodiscard]] std::vector<Game::SoundCue> CuesOf(const std::vector<Game::CombatEvent>& _events,
                                                 const Game::SoundListener& _listener = LISTENER)
{
  std::vector<Game::SoundCue> cues;
  Game::CuesOf(_events, _listener, cues);
  return cues;
}

} // namespace

TEST_CLASS(SoundCueTests)
{
public:
  TEST_METHOD(ASoundFadesWithDistanceAndThenIsGone)
  {
    Assert::AreEqual(1.0f, Game::VolumeAt(0.0f), 1.0e-6f);
    Assert::AreEqual(0.5f, Game::VolumeAt(Game::HALF_VOLUME_METERS), 1.0e-6f);
    Assert::IsTrue(Game::VolumeAt(10.0f) > Game::VolumeAt(20.0f));
    Assert::IsTrue(Game::VolumeAt(Game::HEARING_METERS - 1.0f) > 0.0f);
    Assert::AreEqual(0.0f, Game::VolumeAt(Game::HEARING_METERS), 0.0f);
    Assert::AreEqual(0.0f, Game::VolumeAt(1.0e9f), 0.0f);
  }

  TEST_METHOD(ASoundIsOnTheSideItComesFrom)
  {
    // ADR-007: looking along +Z, +X is to the right.
    Assert::AreEqual(Game::WIDEST_PAN, Game::PanOf(LISTENER, DirectX::XMVectorSet(10.0f, 0.0f, 0.0f, 0.0f)), 1.0e-5f);
    Assert::AreEqual(-Game::WIDEST_PAN, Game::PanOf(LISTENER, DirectX::XMVectorSet(-10.0f, 0.0f, 0.0f, 0.0f)), 1.0e-5f);
    Assert::AreEqual(0.0f, Game::PanOf(LISTENER, DirectX::XMVectorSet(0.0f, 0.0f, 10.0f, 0.0f)), 1.0e-5f);
    Assert::AreEqual(0.0f, Game::PanOf(LISTENER, DirectX::XMVectorSet(0.0f, 0.0f, -10.0f, 0.0f)), 1.0e-5f);
    Assert::IsTrue(Game::PanOf(LISTENER, DirectX::XMVectorSet(5.0f, 0.0f, 5.0f, 0.0f)) > 0.0f);
  }

  TEST_METHOD(TurningTheHeadTurnsTheSound)
  {
    // Turned a quarter right, to face +X: what was ahead along +Z is now on the left.
    const Game::SoundListener turned{.own = PLAYER, .yawRadians = QUARTER_TURN_RADIANS};
    Assert::AreEqual(-Game::WIDEST_PAN, Game::PanOf(turned, DirectX::XMVectorSet(0.0f, 0.0f, 10.0f, 0.0f)), 1.0e-5f);
    Assert::AreEqual(0.0f, Game::PanOf(turned, DirectX::XMVectorSet(10.0f, 0.0f, 0.0f, 0.0f)), 1.0e-5f);
  }

  TEST_METHOD(TheSideIsMeasuredFromWhereTheListenerIs)
  {
    const Game::SoundListener moved{.own = PLAYER, .positionMeters = {100.0f, 0.0f, 0.0f}};
    Assert::IsTrue(Game::PanOf(moved, DirectX::XMVectorSet(90.0f, 0.0f, 0.0f, 0.0f)) < 0.0f);
  }

  TEST_METHOD(ASoundOverheadOrBesideTheListenerHasNoSide)
  {
    Assert::AreEqual(0.0f, Game::PanOf(LISTENER, DirectX::XMVectorSet(0.1f, 30.0f, 0.0f, 0.0f)), 0.0f);
    Assert::AreEqual(0.0f, Game::PanOf(LISTENER, DirectX::XMVectorZero()), 0.0f);
  }

  TEST_METHOD(EachRifleHasItsOwnShot)
  {
    Game::CombatEvent fired = EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER);
    fired.weapon = Game::WeaponKind::PulseRifle;
    Assert::IsTrue(CuesOf({fired}).front().sound == Game::CombatSound::PulseRifleShot);
    fired.weapon = Game::WeaponKind::Autorifle;
    Assert::IsTrue(CuesOf({fired}).front().sound == Game::CombatSound::AutorifleShot);
  }

  TEST_METHOD(ThePlayersOwnShotIsInTheMiddleWhereverTheCameraIs)
  {
    // The camera of a third-person view is behind and beside the soldier; the rifle must not sound off to one side.
    const Game::SoundListener behind{.own = PLAYER, .positionMeters = {3.0f, 2.0f, -4.0f}};
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER)}, behind);
    Assert::IsTrue(cues.size() == 1);
    Assert::AreEqual(Game::OWN_SHOT_VOLUME, cues.front().play.volume, 0.0f);
    Assert::AreEqual(0.0f, cues.front().play.pan, 0.0f);
    Assert::AreEqual(1.0f, cues.front().play.pitch, 0.0f);
  }

  TEST_METHOD(AnotherSoldiersShotIsWhereItWasFired)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::Fired, FOE, FOE, {-24.0f, 0.0f, 0.0f})});
    Assert::IsTrue(cues.size() == 1);
    Assert::AreEqual(Game::OTHER_SHOT_VOLUME * Game::VolumeAt(24.0f), cues.front().play.volume, 1.0e-6f);
    Assert::AreEqual(-Game::WIDEST_PAN, cues.front().play.pan, 1.0e-5f);
  }

  TEST_METHOD(AShotTooFarAwayIsNotPlayed)
  {
    Assert::IsTrue(CuesOf({EventOf(Game::CombatEventKind::Fired, FOE, FOE, {0.0f, 0.0f, Game::HEARING_METERS + 1.0f})}).empty());
  }

  TEST_METHOD(AHitOfThePlayersIsConfirmedHoweverFarOff)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::Hit, PLAYER, FOE, {0.0f, 0.0f, 500.0f})});
    Assert::IsTrue(cues.size() == 1);
    Assert::IsTrue(cues.front().sound == Game::CombatSound::Hit);
    Assert::AreEqual(Game::HIT_CONFIRMED_VOLUME, cues.front().play.volume, 0.0f);
    Assert::AreEqual(0.0f, cues.front().play.pan, 0.0f);
    Assert::AreEqual(1.0f, cues.front().play.pitch, 0.0f);
  }

  TEST_METHOD(AHitToTheHeadSoundsHigher)
  {
    Game::CombatEvent hit = EventOf(Game::CombatEventKind::Hit, PLAYER, FOE);
    hit.toHead = true;
    Assert::AreEqual(Game::HEAD_HIT_PITCH, CuesOf({hit}).front().play.pitch, 0.0f);
  }

  TEST_METHOD(BeingHitSoundsLowerThanHitting)
  {
    const Game::SoundCue taken = CuesOf({EventOf(Game::CombatEventKind::Hit, FOE, PLAYER)}).front();
    Assert::IsTrue(taken.sound == Game::CombatSound::Hit);
    Assert::AreEqual(Game::HIT_TAKEN_VOLUME, taken.play.volume, 0.0f);
    Assert::IsTrue(taken.play.pitch < 1.0f);
    Assert::AreEqual(0.0f, taken.play.pan, 0.0f);
  }

  TEST_METHOD(AHitBetweenOthersIsQuietAndWhereItLanded)
  {
    const Game::SoundCue cue = CuesOf({EventOf(Game::CombatEventKind::Hit, FOE, OTHER_FOE, {12.0f, 0.0f, 0.0f})}).front();
    Assert::AreEqual(Game::OTHER_HIT_VOLUME * 0.5f, cue.play.volume, 1.0e-6f);
    Assert::IsTrue(cue.play.pan > 0.0f);
  }

  TEST_METHOD(TheShieldThePlayerBreaksIsHeardAcrossTheArena)
  {
    const DirectX::XMFLOAT3 distant{0.0f, 0.0f, 120.0f};
    const Game::SoundCue ownDoing = CuesOf({EventOf(Game::CombatEventKind::ShieldBroke, PLAYER, FOE, distant)}).front();
    const Game::SoundCue othersDoing = CuesOf({EventOf(Game::CombatEventKind::ShieldBroke, OTHER_FOE, FOE, distant)}).front();
    Assert::IsTrue(ownDoing.sound == Game::CombatSound::ShieldBreak);
    Assert::AreEqual(Game::OWN_DOING_LEAST_VOLUME, ownDoing.play.volume, 0.0f);
    Assert::IsTrue(othersDoing.play.volume < ownDoing.play.volume);
  }

  TEST_METHOD(ThePlayersOwnShieldAndDeathAreAtFullStrength)
  {
    const std::vector<Game::SoundCue> cues =
      CuesOf({EventOf(Game::CombatEventKind::ShieldBroke, FOE, PLAYER), EventOf(Game::CombatEventKind::Killed, FOE, PLAYER)});
    Assert::IsTrue(cues.size() == 2);
    Assert::IsTrue(cues[0].sound == Game::CombatSound::ShieldBreak);
    Assert::IsTrue(cues[1].sound == Game::CombatSound::Death);
    Assert::AreEqual(Game::FALL_VOLUME, cues[0].play.volume, 0.0f);
    Assert::AreEqual(Game::FALL_VOLUME, cues[1].play.volume, 0.0f);
  }

  TEST_METHOD(AKillNearbyIsLouderThanOneFarOff)
  {
    const Game::SoundCue close = CuesOf({EventOf(Game::CombatEventKind::Killed, PLAYER, FOE, {0.0f, 0.0f, 2.0f})}).front();
    const Game::SoundCue distant = CuesOf({EventOf(Game::CombatEventKind::Killed, PLAYER, FOE, {0.0f, 0.0f, 100.0f})}).front();
    Assert::IsTrue(close.sound == Game::CombatSound::Death);
    Assert::IsTrue(close.play.volume > distant.play.volume);
  }

  TEST_METHOD(NoEventsMakeNoSoundAndTheListIsReplaced)
  {
    std::vector<Game::SoundCue> cues(3);
    Game::CuesOf({}, LISTENER, cues);
    Assert::IsTrue(cues.empty());
  }

  TEST_METHOD(ABusyStepKeepsItsLoudestSounds)
  {
    // More shots than a step may start, each further off than the one before, and the player's own hit last.
    std::vector<Game::CombatEvent> events;
    events.reserve(Game::MAX_CUES_PER_STEP * 2 + 1);
    for (std::size_t index = 0; index < Game::MAX_CUES_PER_STEP * 2; ++index)
    {
      events.push_back(EventOf(Game::CombatEventKind::Fired, FOE, FOE, {0.0f, 0.0f, 80.0f + static_cast<float>(index)}));
    }
    events.push_back(EventOf(Game::CombatEventKind::Hit, PLAYER, FOE));
    const std::vector<Game::SoundCue> cues = CuesOf(events);
    Assert::IsTrue(cues.size() == Game::MAX_CUES_PER_STEP);
    Assert::IsTrue(cues.front().sound == Game::CombatSound::Hit);
    for (std::size_t index = 1; index < cues.size(); ++index)
    {
      Assert::IsTrue(cues[index - 1].play.volume >= cues[index].play.volume);
    }
    // The nearest shots were kept: the quietest one played is the twelfth sound, not the last.
    Assert::AreEqual(Game::OTHER_SHOT_VOLUME * Game::VolumeAt(80.0f + static_cast<float>(Game::MAX_CUES_PER_STEP - 2)),
                     cues.back().play.volume, 1.0e-6f);
  }
};

} // namespace GameAppTests
