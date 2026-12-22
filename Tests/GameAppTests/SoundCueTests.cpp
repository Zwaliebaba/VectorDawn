#include "pch.h"

#include "SoundCue.h"

#include <cstddef>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 7;
constexpr Game::SoldierId FOE = 9;
constexpr Game::SoldierId OTHER_FOE = 11;
constexpr float QUARTER_TURN_RADIANS = 1.57079633f;
constexpr float TOLERANCE = 0.0001f;

// Ears at the middle of the world, looking along +Z.
constexpr Neuron::SoundListener LISTENER{};

[[nodiscard]] Game::CombatEvent EventOf(Game::CombatEventKind _kind, Game::SoldierId _source, Game::SoldierId _target,
                                        const XMFLOAT3& _position = {})
{
  return {.kind = _kind, .source = _source, .target = _target, .position = _position};
}

[[nodiscard]] std::vector<Game::SoundCue> CuesOf(const std::vector<Game::CombatEvent>& _events)
{
  std::vector<Game::SoundCue> cues;
  Game::CuesOf(_events, PLAYER, LISTENER, Game::SoundTable{}, cues);
  return cues;
}

[[nodiscard]] Neuron::SoundListener ListenerAt(const XMFLOAT3& _feet, float _yawRadians, float _pitchRadians)
{
  return Game::ListenerAt(XMLoadFloat3(&_feet), XMVectorZero(), _yawRadians, _pitchRadians);
}

} // namespace

TEST_CLASS(SoundCueTests)
{
public:
  TEST_METHOD(EachRifleHasItsOwnShot)
  {
    Game::CombatEvent pulse = EventOf(Game::CombatEventKind::Fired, FOE, FOE, {0.0f, 0.0f, 10.0f});
    Game::CombatEvent automatic = pulse;
    automatic.weapon = Game::WeaponKind::Autorifle;
    const std::vector<Game::SoundCue> cues = CuesOf({pulse, automatic});
    Assert::AreEqual(std::size_t{2}, cues.size());
    Assert::IsTrue(cues[0].sound == Game::SoundUse::PulseRifleShot);
    Assert::IsTrue(cues[1].sound == Game::SoundUse::AutorifleShot);
  }

  TEST_METHOD(ARunnersBlowIsHeardFromWhereItIsStruckAndAgainWhenItLands)
  {
    Game::CombatEvent blow = EventOf(Game::CombatEventKind::Fired, FOE, FOE, {0.0f, 0.0f, 1.0f});
    blow.weapon = Game::WeaponKind::Strike;
    Game::CombatEvent landed = EventOf(Game::CombatEventKind::Hit, FOE, PLAYER);
    landed.weapon = Game::WeaponKind::Strike;
    const std::vector<Game::SoundCue> cues = CuesOf({blow, landed});
    Assert::AreEqual(std::size_t{2}, cues.size());
    Assert::IsTrue(cues[0].sound == Game::SoundUse::RunnerStrike && cues[0].placed);
    Assert::AreEqual(1.0f, cues[0].emitter.positionMeters.z);
    Assert::IsTrue(cues[1].sound == Game::SoundUse::HitPlating && !cues[1].placed);
  }

  TEST_METHOD(ThePlayersOwnShotIsFlatWhereverItWasFired)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER, {30.0f, 0.0f, 0.0f})});
    Assert::AreEqual(std::size_t{1}, cues.size());
    Assert::IsFalse(cues[0].placed);
    Assert::AreEqual(Game::OWN_SHOT_VOLUME, cues[0].flat.volume, 0.0f);
    Assert::AreEqual(0.0f, cues[0].flat.pan, 0.0f);
  }

  TEST_METHOD(AnotherSoldiersShotIsPlacedWhereItWasFired)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::Fired, FOE, FOE, {20.0f, 1.4f, -5.0f})});
    Assert::AreEqual(std::size_t{1}, cues.size());
    Assert::IsTrue(cues[0].placed);
    Assert::AreEqual(20.0f, cues[0].emitter.positionMeters.x, 0.0f);
    Assert::AreEqual(1.4f, cues[0].emitter.positionMeters.y, 0.0f);
    Assert::AreEqual(-5.0f, cues[0].emitter.positionMeters.z, 0.0f);
    Assert::AreEqual(Game::OTHER_SHOT_VOLUME, cues[0].emitter.volume, 0.0f);
    Assert::AreEqual(Game::SHOT_FALLOFF.silentMeters, cues[0].emitter.falloff.silentMeters, 0.0f);
    Assert::AreEqual(Game::SHOT_PRIORITY, cues[0].emitter.priority);
  }

  TEST_METHOD(AShotIsHeardAcrossTheChunkAndNotPastIt)
  {
    Assert::AreEqual(std::size_t{1}, CuesOf({EventOf(Game::CombatEventKind::Fired, FOE, FOE, {0.0f, 0.0f, 240.0f})}).size());
    Assert::AreEqual(std::size_t{0}, CuesOf({EventOf(Game::CombatEventKind::Fired, FOE, FOE, {0.0f, 0.0f, 260.0f})}).size());
  }

  TEST_METHOD(AHitOfThePlayersIsConfirmedFlatHoweverFarOff)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::Hit, PLAYER, FOE, {0.0f, 0.0f, 500.0f})});
    Assert::AreEqual(std::size_t{1}, cues.size());
    Assert::IsFalse(cues[0].placed);
    Assert::AreEqual(Game::HIT_CONFIRMED_VOLUME, cues[0].flat.volume, 0.0f);
    Assert::AreEqual(1.0f, cues[0].flat.pitch, 0.0f);
  }

  TEST_METHOD(AHitToTheHeadSoundsHigher)
  {
    Game::CombatEvent hit = EventOf(Game::CombatEventKind::Hit, PLAYER, FOE);
    hit.toHead = true;
    const std::vector<Game::SoundCue> cues = CuesOf({hit});
    Assert::AreEqual(Game::HEAD_HIT_PITCH, cues[0].flat.pitch, 0.0f);
  }

  TEST_METHOD(BeingHitIsFlatAndLowerThanHitting)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::Hit, FOE, PLAYER, {5.0f, 0.0f, 5.0f})});
    Assert::AreEqual(std::size_t{1}, cues.size());
    Assert::IsFalse(cues[0].placed);
    Assert::AreEqual(Game::HIT_TAKEN_VOLUME, cues[0].flat.volume, 0.0f);
    Assert::AreEqual(Game::HIT_TAKEN_PITCH, cues[0].flat.pitch, 0.0f);
  }

  TEST_METHOD(AHitBetweenOthersIsPlacedAndDoesNotCarryFar)
  {
    const std::vector<Game::SoundCue> nearby = CuesOf({EventOf(Game::CombatEventKind::Hit, FOE, OTHER_FOE, {0.0f, 0.0f, 30.0f})});
    Assert::AreEqual(std::size_t{1}, nearby.size());
    Assert::IsTrue(nearby[0].placed);
    Assert::AreEqual(Game::HIT_PRIORITY, nearby[0].emitter.priority);
    Assert::AreEqual(std::size_t{0}, CuesOf({EventOf(Game::CombatEventKind::Hit, FOE, OTHER_FOE, {0.0f, 0.0f, 70.0f})}).size());
  }

  TEST_METHOD(TheShieldThePlayerBreaksIsHeardTwiceOverPlacedAndFlat)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::ShieldBroke, PLAYER, FOE, {0.0f, 0.0f, 100.0f})});
    Assert::AreEqual(std::size_t{2}, cues.size());
    Assert::IsTrue(cues[0].placed);
    Assert::IsTrue(cues[0].sound == Game::SoundUse::ShieldBreak);
    Assert::AreEqual(Game::FALL_PRIORITY, cues[0].emitter.priority);
    Assert::IsFalse(cues[1].placed);
    Assert::IsTrue(cues[1].sound == Game::SoundUse::ShieldBreak);
    Assert::AreEqual(Game::OWN_DOING_VOLUME, cues[1].flat.volume, 0.0f);
  }

  TEST_METHOD(TheShieldThePlayerBreaksTooFarToHearIsStillHeardFlat)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::ShieldBroke, PLAYER, FOE, {0.0f, 0.0f, 200.0f})});
    Assert::AreEqual(std::size_t{1}, cues.size());
    Assert::IsFalse(cues[0].placed);
  }

  TEST_METHOD(AShieldBrokenByAnotherIsPlacedOnly)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::ShieldBroke, FOE, OTHER_FOE, {0.0f, 0.0f, 20.0f})});
    Assert::AreEqual(std::size_t{1}, cues.size());
    Assert::IsTrue(cues[0].placed);
  }

  TEST_METHOD(ThePlayersOwnShieldAndDeathAreFlatAtFullStrength)
  {
    const std::vector<Game::SoundCue> cues = CuesOf({EventOf(Game::CombatEventKind::ShieldBroke, FOE, PLAYER, {50.0f, 0.0f, 0.0f}),
                                                     EventOf(Game::CombatEventKind::Killed, FOE, PLAYER, {50.0f, 0.0f, 0.0f})});
    Assert::AreEqual(std::size_t{2}, cues.size());
    Assert::IsTrue(cues[0].sound == Game::SoundUse::ShieldBreak);
    Assert::IsTrue(cues[1].sound == Game::SoundUse::Death);
    Assert::IsFalse(cues[0].placed);
    Assert::IsFalse(cues[1].placed);
    Assert::AreEqual(Game::FALL_VOLUME, cues[0].flat.volume, 0.0f);
    Assert::AreEqual(Game::FALL_VOLUME, cues[1].flat.volume, 0.0f);
  }

  TEST_METHOD(NoEventsMakeNoSoundAndTheListIsReplaced)
  {
    std::vector<Game::SoundCue> cues(3);
    Game::CuesOf({}, PLAYER, LISTENER, Game::SoundTable{}, cues);
    Assert::AreEqual(std::size_t{0}, cues.size());
  }

  TEST_METHOD(ABusyStepKeepsThePlayersOwnSoundsAndThenTheLoudest)
  {
    // Twenty shots of others, each further off than the last, and one of the player's own at the end.
    std::vector<Game::CombatEvent> events;
    events.reserve(21);
    for (int index = 0; index < 20; ++index)
    {
      events.push_back(EventOf(Game::CombatEventKind::Fired, FOE, FOE, {0.0f, 0.0f, 10.0f + 10.0f * static_cast<float>(index)}));
    }
    events.push_back(EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER));
    const std::vector<Game::SoundCue> cues = CuesOf(events);
    Assert::AreEqual(Game::MAX_CUES_PER_STEP, cues.size());
    Assert::IsFalse(cues[0].placed);
    for (std::size_t index = 1; index < cues.size(); ++index)
    {
      Assert::IsTrue(cues[index].placed);
      // The eleven nearest: none further than 110 m.
      Assert::IsTrue(cues[index].emitter.positionMeters.z <= 110.0f + TOLERANCE);
    }
  }

  TEST_METHOD(TheEarsAreAtTheSoldiersHeadAndLookWhereTheCameraLooks)
  {
    const Neuron::SoundListener level = ListenerAt({10.0f, 2.0f, -4.0f}, 0.0f, 0.0f);
    Assert::AreEqual(10.0f, level.positionMeters.x, TOLERANCE);
    Assert::AreEqual(2.0f + Game::EAR_HEIGHT_METERS, level.positionMeters.y, TOLERANCE);
    Assert::AreEqual(-4.0f, level.positionMeters.z, TOLERANCE);
    Assert::AreEqual(1.0f, level.front.z, TOLERANCE);
    Assert::AreEqual(1.0f, level.up.y, TOLERANCE);

    // A quarter turn to the right looks along +X, and up is still up.
    const Neuron::SoundListener turned = ListenerAt({}, QUARTER_TURN_RADIANS, 0.0f);
    Assert::AreEqual(1.0f, turned.front.x, TOLERANCE);
    Assert::AreEqual(0.0f, turned.front.z, TOLERANCE);
    Assert::AreEqual(1.0f, turned.up.y, TOLERANCE);
  }

  TEST_METHOD(LookingUpTipsTheEarsBackAndKeepsThemSquare)
  {
    const Neuron::SoundListener raised = ListenerAt({}, 0.0f, 0.5f);
    Assert::IsTrue(raised.front.y > 0.0f);
    Assert::IsTrue(raised.up.y > 0.0f);
    Assert::IsTrue(raised.up.z < 0.0f);
    const float across = raised.front.x * raised.up.x + raised.front.y * raised.up.y + raised.front.z * raised.up.z;
    const float upLength = raised.up.x * raised.up.x + raised.up.y * raised.up.y + raised.up.z * raised.up.z;
    Assert::AreEqual(0.0f, across, TOLERANCE);
    Assert::AreEqual(1.0f, upLength, TOLERANCE);
  }

  TEST_METHOD(TheCheckForTheEarsStartsAheadAndGoesRoundByTheRight)
  {
    const XMFLOAT3 first = Game::CircleStopAt(LISTENER, 0);
    Assert::AreEqual(0.0f, first.x, TOLERANCE);
    Assert::AreEqual(Game::CIRCLE_METERS, first.z, TOLERANCE);
    const XMFLOAT3 quarter = Game::CircleStopAt(LISTENER, 3);
    Assert::AreEqual(Game::CIRCLE_METERS, quarter.x, TOLERANCE);
    Assert::AreEqual(0.0f, quarter.z, TOLERANCE);
    const XMFLOAT3 half = Game::CircleStopAt(LISTENER, 6);
    Assert::AreEqual(-Game::CIRCLE_METERS, half.z, TOLERANCE);
    const XMFLOAT3 threeQuarters = Game::CircleStopAt(LISTENER, 9);
    Assert::AreEqual(-Game::CIRCLE_METERS, threeQuarters.x, TOLERANCE);
  }

  TEST_METHOD(TheCheckForTheEarsEndsWithAnArcOverTheHead)
  {
    const XMFLOAT3 ahead = Game::CircleStopAt(LISTENER, Game::CIRCLE_LEVEL_STOPS);
    Assert::AreEqual(Game::CIRCLE_METERS, ahead.z, TOLERANCE);
    Assert::AreEqual(0.0f, ahead.y, TOLERANCE);
    const XMFLOAT3 above = Game::CircleStopAt(LISTENER, Game::CIRCLE_LEVEL_STOPS + 2);
    Assert::AreEqual(Game::CIRCLE_METERS, above.y, TOLERANCE);
    Assert::AreEqual(0.0f, above.z, TOLERANCE);
    const XMFLOAT3 behind = Game::CircleStopAt(LISTENER, Game::CIRCLE_STOPS - 1);
    Assert::AreEqual(-Game::CIRCLE_METERS, behind.z, TOLERANCE);
    Assert::AreEqual(0.0f, behind.y, TOLERANCE);
  }
};

} // namespace GameAppTests
