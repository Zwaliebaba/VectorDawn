#include "pch.h"

#include "CombatEffects.h"
#include "EffectShape.h"
#include "SoldierShape.h"
#include "TestRig.h"
#include "Tuning.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 1;
constexpr Game::SoldierId ENEMY = 7;
constexpr Game::SoldierId OTHER_ENEMY = 8;
constexpr float FRAME_SECONDS = 1.0f / 60.0f;
constexpr XMFLOAT3 CHEST{100.0f, Game::SHOT_ORIGIN_HEIGHT_METERS, 100.0f};
constexpr XMFLOAT3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float BOLT_METERS_PER_SECOND = Game::PULSE_RIFLE.boltMetersPerSecond;

// Level ground two hundred meters square, with the middle at (100, 0, 100).
[[nodiscard]] Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), std::move(_cover)};
}

[[nodiscard]] Game::CombatEvent Fired(Game::SoldierId _source, Game::WeaponKind _weapon, const XMFLOAT3& _from = CHEST,
                                      const XMFLOAT3& _direction = AHEAD)
{
  return {.kind = Game::CombatEventKind::Fired,
          .source = _source,
          .target = _source,
          .weapon = _weapon,
          .position = _from,
          .direction = _direction};
}

[[nodiscard]] Game::CombatEvent Landed(Game::CombatEventKind _kind, Game::SoldierId _source, Game::SoldierId _target,
                                       Game::WeaponKind _weapon, const XMFLOAT3& _at)
{
  return {.kind = _kind, .source = _source, .target = _target, .weapon = _weapon, .position = _at, .direction = AHEAD};
}

[[nodiscard]] Game::SoldierView Soldier(Game::SoldierId _id, const XMFLOAT3& _feet, float _shieldPoints = 90.0f,
                                        float _platingPoints = 110.0f, bool _dashing = false)
{
  return {.id = _id, .feet = _feet, .shieldPoints = _shieldPoints, .platingPoints = _platingPoints, .dashing = _dashing};
}

// Advance by whole frames until `_seconds` have passed.
void Run(Game::CombatEffects& _effects, float _seconds, const std::vector<Game::SoldierView>& _soldiers = {})
{
  const int frames = static_cast<int>(std::lround(_seconds / FRAME_SECONDS));
  for (int frame = 0; frame < frames; ++frame)
  {
    _effects.Advance(FRAME_SECONDS, _soldiers, PLAYER);
  }
}

// Advance for as long as a bolt takes to fly `_meters`, in frames of two meters each. The tests of
// the bolts are written in meters, so that they hold whatever speed the bolt is tuned to.
void Fly(Game::CombatEffects& _effects, float _meters, const std::vector<Game::SoldierView>& _soldiers = {})
{
  constexpr float METERS_A_FRAME = 2.0f;
  const int frames = static_cast<int>(std::lround(_meters / METERS_A_FRAME));
  for (int frame = 0; frame < frames; ++frame)
  {
    _effects.Advance(METERS_A_FRAME / BOLT_METERS_PER_SECOND, _soldiers, PLAYER);
  }
}

// The lead that draws a bolt of someone else's twelve meters ahead of where the events' clock has it.
constexpr float TWELVE_METERS_OF_LEAD_SECONDS = 12.0f / BOLT_METERS_PER_SECOND;

[[nodiscard]] std::size_t CountOf(const Game::CombatEffects& _effects, Game::ImpactKind _kind)
{
  return static_cast<std::size_t>(
    std::ranges::count_if(_effects.Impacts(), [_kind](const Game::CombatEffects::Impact& _impact) { return _impact.kind == _kind; }));
}

[[nodiscard]] std::size_t VerticesOf(const std::vector<Neuron::EffectVertex>& _vertices, Game::EffectTexture _texture)
{
  return static_cast<std::size_t>(std::ranges::count_if(_vertices, [_texture](const Neuron::EffectVertex& _vertex)
                                                        { return _vertex.texture.z == Game::LayerOf(_texture); }));
}

[[nodiscard]] std::size_t PlainVerticesOf(const std::vector<Neuron::EffectVertex>& _vertices)
{
  return static_cast<std::size_t>(
    std::ranges::count_if(_vertices, [](const Neuron::EffectVertex& _vertex) { return _vertex.texture.z < 0.0f; }));
}

// Somewhere behind and above the middle of the field, as the chase camera is.
constexpr XMVECTORF32 EYE = {{{100.0f, 3.0f, 94.0f, 0.0f}}};

} // namespace

TEST_CLASS(CombatEffectsTests)
{
public:
  TEST_METHOD(APulseShotStartsABoltAndAFlash)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});

    Assert::IsTrue(effects.Bolts().size() == 1);
    Assert::IsTrue(effects.Flashes().size() == 1);
    Assert::IsTrue(effects.Tracers().empty());
    Assert::IsFalse(effects.Bolts()[0].hostile);
    Assert::AreEqual(Game::PULSE_RIFLE.reachMeters, effects.Bolts()[0].endMeters, 0.0f);
  }

  TEST_METHOD(ARunnersBlowStartsNoLightOfItsOwnAndSparksWhereItLands)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::Strike)}, {.own = PLAYER});
    Assert::IsTrue(effects.Bolts().empty() && effects.Tracers().empty() && effects.Flashes().empty());

    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, ENEMY, PLAYER, Game::WeaponKind::Strike, {100.0f, 1.0f, 100.3f})},
                 {.own = PLAYER});
    Assert::IsTrue(effects.Impacts().size() == 1);
  }

  TEST_METHOD(ASlugShotStartsATracerAndAFlashAndNoBolt)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::Autorifle)}, {.own = PLAYER});

    Assert::IsTrue(effects.Bolts().empty());
    Assert::IsTrue(effects.Tracers().size() == 1);
    Assert::IsTrue(effects.Tracers()[0].hostile);
    // Level ground and a level shot: the slug runs out of ground or of reach, whichever is first, straight ahead.
    Assert::AreEqual(CHEST.x, effects.Tracers()[0].to.x, 1.0e-3f);
    Assert::IsTrue(effects.Tracers()[0].to.z > CHEST.z + 50.0f);
    Run(effects, Game::TRACER_SECONDS + FRAME_SECONDS);
    Assert::IsTrue(effects.Tracers().empty());
  }

  TEST_METHOD(ABoltFliesAtTheSpeedTheServerFliesIt)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    Fly(effects, 30.0f);

    Assert::IsTrue(effects.Bolts().size() == 1);
    Assert::AreEqual(30.0f, effects.Bolts()[0].drawnMeters, 0.01f);
    const XMVECTOR head = Game::CombatEffects::BoltHead(effects.Bolts()[0]);
    Assert::AreEqual(CHEST.z + 30.0f, XMVectorGetZ(head), 0.01f);
    Assert::AreEqual(CHEST.y, XMVectorGetY(head), 1.0e-3f);
  }

  TEST_METHOD(ABoltDiesAtItsReachWithoutAMark)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    Fly(effects, 54.0f);
    Assert::IsTrue(effects.Bolts().size() == 1);
    Fly(effects, 36.0f);
    Assert::IsTrue(effects.Bolts().empty());
    Assert::IsTrue(effects.Impacts().empty());
  }

  TEST_METHOD(ABoltEndsOnCoverAndMarksIt)
  {
    // A wall twenty meters ahead.
    const Game::Arena arena = LevelArena({{.min = {90.0f, 0.0f, 120.0f}, .max = {110.0f, 4.0f, 122.0f}}});
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    Assert::AreEqual(20.0f, effects.Bolts()[0].endMeters, 1.0e-3f);

    Run(effects, 0.2f);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Surface) == 1);
    Assert::AreEqual(120.0f, effects.Impacts()[0].position.z, 1.0e-2f);
    Assert::IsTrue(effects.Impacts()[0].hostile);

    // Nothing of it is drawn past the wall.
    std::vector<Neuron::EffectVertex> vertices;
    effects.Build(vertices);
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      Assert::IsTrue(vertex.position.z < 120.5f);
    }
  }

  TEST_METHOD(AHitEndsTheBoltThatFlewThatFar)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const Game::CombatEffects::Scene scene{.own = PLAYER};
    // Two bolts from the player twenty meters apart, and one from someone else.
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle), Fired(ENEMY, Game::WeaponKind::PulseRifle)}, scene);
    Fly(effects, 20.0f);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, scene);
    Fly(effects, 8.0f);
    Assert::IsTrue(effects.Bolts().size() == 3);

    // The first has flown 28 meters. The server says it hit at 26.
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::PulseRifle, {100.0f, 1.4f, 126.0f})},
                 scene);

    Assert::IsTrue(effects.Bolts().size() == 2);
    Assert::IsTrue(effects.Bolts()[0].source == ENEMY);
    Assert::IsTrue(effects.Bolts()[1].source == PLAYER);
    Assert::AreEqual(8.0f, effects.Bolts()[1].drawnMeters, 0.01f);
    Assert::IsTrue(effects.Impacts().size() == 1);
  }

  TEST_METHOD(AHitFarFromEveryBoltEndsNone)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    Run(effects, Game::TICK_SECONDS);
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::PulseRifle, {100.0f, 1.4f, 140.0f})},
                 {.own = PLAYER});
    Assert::IsTrue(effects.Bolts().size() == 1);
  }

  TEST_METHOD(ABoltSomeoneElseFiredIsDrawnAheadByTheLead)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const Game::CombatEffects::Scene scene{.own = PLAYER, .leadSeconds = TWELVE_METERS_OF_LEAD_SECONDS};
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle), Fired(PLAYER, Game::WeaponKind::PulseRifle)}, scene);

    // It does not jump: it starts at the muzzle and makes the lead up in flight.
    Assert::AreEqual(0.0f, effects.Bolts()[0].drawnMeters, 0.0f);
    Fly(effects, 24.0f);
    const Game::CombatEffects::Bolt& theirs = effects.Bolts()[0];
    const Game::CombatEffects::Bolt& own = effects.Bolts()[1];
    Assert::AreEqual(36.0f, theirs.drawnMeters, 0.05f);
    Assert::AreEqual(24.0f, theirs.wireMeters, 0.05f);
    // The player's own bolt is where the event's arrival puts it: its hits are the server's to call.
    Assert::AreEqual(24.0f, own.drawnMeters, 0.05f);
  }

  TEST_METHOD(ThePlayersOwnBoltLeavesAtTheClickAndLandsWithTheServersWord)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)},
                 {.own = PLAYER, .leadSeconds = TWELVE_METERS_OF_LEAD_SECONDS, .ownAhead = true});
    Assert::AreEqual(-12.0f, effects.Bolts().front().wireMeters, 1.0e-3f);
    Fly(effects, 12.0f);
    Assert::AreEqual(6.0f, effects.Bolts().front().drawnMeters, 0.1f);
    Assert::AreEqual(0.0f, effects.Bolts().front().wireMeters, 0.1f);
    // It gives its head start up by half of the way it could have gone, and is then where the server has it.
    Fly(effects, 18.0f);
    Assert::AreEqual(18.0f, effects.Bolts().front().drawnMeters, 0.1f);
    Assert::AreEqual(18.0f, effects.Bolts().front().wireMeters, 0.1f);
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::PulseRifle, {100.0f, 1.3f, 118.0f})},
                 {.own = PLAYER});
    Assert::IsTrue(effects.Bolts().empty());
  }

  TEST_METHOD(AShotFiredAheadStopsAtWhoeverIsInItsWay)
  {
    const Game::Arena arena = LevelArena();
    const std::vector<Game::SoldierView> soldiers = {Soldier(ENEMY, {100.0f, 0.0f, 106.0f})};
    const Game::CombatEffects::Scene scene{
      .own = PLAYER, .leadSeconds = TWELVE_METERS_OF_LEAD_SECONDS, .ownAhead = true, .others = soldiers};

    Game::CombatEffects bolts(arena);
    bolts.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, scene);
    Fly(bolts, 16.0f, soldiers);
    Assert::IsTrue(bolts.Bolts().front().spent);
    Assert::IsTrue(bolts.Bolts().front().drawnMeters < 6.0f);
    Assert::IsTrue(bolts.Impacts().empty()); // that it hit is the server's to say

    Game::CombatEffects slugs(arena);
    slugs.Play(std::vector{Fired(PLAYER, Game::WeaponKind::Autorifle)}, scene);
    Assert::IsTrue(slugs.Tracers().front().to.z < 106.0f);
    Assert::IsTrue(slugs.Impacts().empty());
  }

  TEST_METHOD(ALeadIsBelievedOnlySoFar)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, {.own = PLAYER, .leadSeconds = 5.0f});
    Assert::AreEqual(Game::MAX_LEAD_SECONDS, effects.Bolts()[0].leadSecondsLeft, 0.0f);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, {.own = PLAYER, .leadSeconds = -1.0f});
    Assert::AreEqual(0.0f, effects.Bolts()[1].leadSecondsLeft, 0.0f);
  }

  TEST_METHOD(ABoltDrawnAheadEndsOnTheSoldierInItsWay)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    // The enemy fires at the player, who stands thirty meters down the line.
    const std::vector<Game::SoldierView> soldiers{Soldier(ENEMY, {100.0f, 0.0f, 100.0f}), Soldier(PLAYER, {100.0f, 0.0f, 130.0f})};
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, {.own = PLAYER, .leadSeconds = TWELVE_METERS_OF_LEAD_SECONDS});
    Fly(effects, 24.0f, soldiers);

    // It stopped at the player's front and is no longer drawn, though the server has not spoken yet.
    Assert::IsTrue(effects.Bolts().size() == 1);
    Assert::IsTrue(effects.Bolts()[0].spent);
    Assert::AreEqual(30.0f - Game::CHARACTER_RADIUS_METERS, effects.Bolts()[0].drawnMeters, 1.0e-2f);
    std::vector<Neuron::EffectVertex> vertices;
    effects.Build(vertices);
    Assert::IsTrue(vertices.empty()); // the muzzle flash went out long ago
  }

  TEST_METHOD(TheServersHitFindsABoltThatAlreadyStopped)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const Game::CombatEffects::Scene scene{.own = PLAYER, .leadSeconds = TWELVE_METERS_OF_LEAD_SECONDS};
    const std::vector<Game::SoldierView> soldiers{Soldier(ENEMY, {100.0f, 0.0f, 100.0f}), Soldier(PLAYER, {100.0f, 0.0f, 130.0f})};
    // Two bolts twenty meters apart. The first stops on the player; the second is still on its way.
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, scene);
    Fly(effects, 20.0f, soldiers);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, scene);
    Fly(effects, 12.0f, soldiers);
    Assert::IsTrue(effects.Bolts().size() == 2);
    Assert::IsTrue(effects.Bolts()[0].spent);
    Assert::IsFalse(effects.Bolts()[1].spent);

    // The server's word arrives when the first would have reached the player by the events' clock: 32 meters flown.
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, ENEMY, PLAYER, Game::WeaponKind::PulseRifle, {100.0f, 1.4f, 129.65f})},
                 scene);
    Assert::IsTrue(effects.Bolts().size() == 1);
    Assert::IsFalse(effects.Bolts()[0].spent); // the one still flying was left alone
  }

  TEST_METHOD(ABoltDrawnAheadPassesItsShooterAndTheDead)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const std::vector<Game::SoldierView> soldiers{Soldier(ENEMY, {100.0f, 0.0f, 100.0f}),
                                                  Soldier(OTHER_ENEMY, {100.0f, 0.0f, 110.0f}, 0.0f, 0.0f)};
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, {.own = PLAYER, .leadSeconds = TWELVE_METERS_OF_LEAD_SECONDS});
    Fly(effects, 24.0f, soldiers);
    Assert::IsFalse(effects.Bolts()[0].spent);
    Assert::IsTrue(effects.Bolts()[0].drawnMeters > 30.0f);
  }

  TEST_METHOD(ABoltOnTheEventsClockWaitsForTheServersWord)
  {
    // The player's own bolt meets an enemy as drawn, which is where the enemy was a moment ago. Whether it hit is the server's to say.
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const std::vector<Game::SoldierView> soldiers{Soldier(PLAYER, {100.0f, 0.0f, 100.0f}), Soldier(ENEMY, {100.0f, 0.0f, 120.0f})};
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER, .leadSeconds = TWELVE_METERS_OF_LEAD_SECONDS});
    Fly(effects, 30.0f, soldiers);
    Assert::IsFalse(effects.Bolts()[0].spent);
    Assert::AreEqual(30.0f, effects.Bolts()[0].drawnMeters, 0.05f);
  }

  TEST_METHOD(AHitLandsOnTheShieldUntilItBreaksAndOnPlatingAfter)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const Game::CombatEffects::Scene scene{.own = PLAYER};
    const XMFLOAT3 at{100.0f, 1.2f, 120.0f};
    Run(effects, FRAME_SECONDS, {Soldier(ENEMY, {100.0f, 0.0f, 120.0f}, 12.0f)});

    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at)}, scene);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Shield) == 1);

    // The hit that breaks the shield still landed on it, and the break shows as its own light.
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at),
                             Landed(Game::CombatEventKind::ShieldBroke, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at)},
                 scene);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Shield) == 2);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::ShieldBreak) == 1);

    // The soldier is drawn a little in the past and still shows a few points. The next hit is on plating all the same.
    Run(effects, FRAME_SECONDS, {Soldier(ENEMY, {100.0f, 0.0f, 120.0f}, 5.0f)});
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at)}, scene);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Plating) == 1);

    // Once the shield is seen to refill, hits land on it again.
    Run(effects, FRAME_SECONDS, {Soldier(ENEMY, {100.0f, 0.0f, 120.0f}, 0.0f)});
    Run(effects, FRAME_SECONDS, {Soldier(ENEMY, {100.0f, 0.0f, 120.0f}, 3.0f)});
    const std::size_t before = CountOf(effects, Game::ImpactKind::Shield);
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at)}, scene);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Shield) == before + 1);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Plating) == 1);
  }

  TEST_METHOD(ASoldierFirstSeenWithNoShieldIsHitOnPlating)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    Run(effects, FRAME_SECONDS, {Soldier(ENEMY, {100.0f, 0.0f, 120.0f}, 0.0f)});
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::PulseRifle, {100.0f, 1.2f, 120.0f}),
                             Landed(Game::CombatEventKind::Hit, PLAYER, OTHER_ENEMY, Game::WeaponKind::PulseRifle, {90.0f, 1.2f, 120.0f})},
                 {.own = PLAYER});
    // And so is one never seen at all.
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Plating) == 2);
  }

  TEST_METHOD(ASlugThatHitsStopsItsTracerThere)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const XMFLOAT3 at{100.0f, 1.4f, 112.0f};
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::Autorifle), Fired(ENEMY, Game::WeaponKind::Autorifle, {50.0f, 1.4f, 50.0f}),
                             Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at)},
                 {.own = PLAYER});

    Assert::AreEqual(112.0f, effects.Tracers()[0].to.z, 0.0f);
    Assert::IsTrue(effects.Tracers()[1].to.z > 150.0f); // the other shooter's slug flew on
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Surface) == 0);
  }

  TEST_METHOD(ASlugThatMissesMarksTheCoverItEndsOn)
  {
    const Game::Arena arena = LevelArena({{.min = {90.0f, 0.0f, 120.0f}, .max = {110.0f, 4.0f, 122.0f}}});
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::Autorifle)}, {.own = PLAYER});
    Assert::AreEqual(120.0f, effects.Tracers()[0].to.z, 1.0e-2f);
    Assert::IsTrue(CountOf(effects, Game::ImpactKind::Surface) == 1);

    // A hit that comes a step later is some other shot's, and leaves this tracer alone.
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, {100.0f, 1.4f, 105.0f})},
                 {.own = PLAYER});
    Assert::AreEqual(120.0f, effects.Tracers()[0].to.z, 1.0e-2f);
  }

  TEST_METHOD(ADashLeavesAStreakAndOneFlare)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    Run(effects, FRAME_SECONDS, {Soldier(ENEMY, {100.0f, 0.0f, 100.0f})});
    Assert::IsTrue(effects.DashStreaks().empty());

    // Four frames of a dash along +X at the dash's speed.
    const float stepMeters = Game::DASH_METERS_PER_SECOND * FRAME_SECONDS;
    for (int frame = 1; frame <= 4; ++frame)
    {
      Run(effects, FRAME_SECONDS, {Soldier(ENEMY, {100.0f + stepMeters * static_cast<float>(frame), 0.0f, 100.0f}, 90.0f, 110.0f, true)});
    }
    const auto isFlare = [](const Game::CombatEffects::DashStreak& _streak) { return _streak.flare; };
    Assert::IsTrue(effects.DashStreaks().size() == 5);
    Assert::IsTrue(std::ranges::count_if(effects.DashStreaks(), isFlare) == 1);
    Assert::IsTrue(effects.DashStreaks()[0].flare);
    Assert::IsTrue(effects.DashStreaks()[0].hostile);
    // The streak runs where the soldier ran, at the height of its middle, each piece from where the last ended.
    Assert::AreEqual(Game::DASH_STREAK_HEIGHT_METERS, effects.DashStreaks()[1].from.y, 0.0f);
    Assert::AreEqual(effects.DashStreaks()[1].to.x, effects.DashStreaks()[2].from.x, 0.0f);

    Run(effects, 0.5f, {Soldier(ENEMY, {101.5f, 0.0f, 100.0f})});
    Assert::IsTrue(effects.DashStreaks().empty());
  }

  TEST_METHOD(ASoldierPutSomewhereElseLeavesNoStreak)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    Run(effects, FRAME_SECONDS, {Soldier(PLAYER, {100.0f, 0.0f, 100.0f}, 90.0f, 110.0f, true)});
    Run(effects, FRAME_SECONDS, {Soldier(PLAYER, {150.0f, 0.0f, 100.0f}, 90.0f, 110.0f, true)});
    // Nor does one who is not moving, or who is dead.
    Run(effects, FRAME_SECONDS, {Soldier(PLAYER, {150.0f, 0.0f, 100.0f}, 90.0f, 110.0f, true)});
    Run(effects, FRAME_SECONDS, {Soldier(PLAYER, {150.2f, 0.0f, 100.0f}, 0.0f, 0.0f, true)});
    Assert::IsTrue(effects.DashStreaks().empty());
  }

  TEST_METHOD(EveryLightGoesOut)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const XMFLOAT3 at{100.0f, 1.2f, 104.0f};
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle), Fired(ENEMY, Game::WeaponKind::Autorifle),
                             Landed(Game::CombatEventKind::Hit, ENEMY, PLAYER, Game::WeaponKind::Autorifle, at),
                             Landed(Game::CombatEventKind::ShieldBroke, ENEMY, PLAYER, Game::WeaponKind::Autorifle, at),
                             Landed(Game::CombatEventKind::Killed, ENEMY, PLAYER, Game::WeaponKind::Autorifle, at)},
                 {.own = PLAYER});
    std::vector<Neuron::EffectVertex> vertices;
    Run(effects, FRAME_SECONDS);
    effects.Build(vertices);
    Assert::IsFalse(vertices.empty());
    Assert::IsTrue(vertices.size() % 3 == 0);
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      Assert::IsTrue(std::isfinite(vertex.position.x) && std::isfinite(vertex.position.y) && std::isfinite(vertex.position.z));
      Assert::IsTrue(vertex.light.w >= 0.0f);
    }

    Run(effects, 1.0f);
    effects.Build(vertices);
    Assert::IsTrue(vertices.empty());
    Assert::IsTrue(effects.Bolts().empty());
  }

  TEST_METHOD(BoltsAreBuiltFirst)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    Run(effects, FRAME_SECONDS);
    std::vector<Neuron::EffectVertex> vertices(7); // what was in the list goes
    effects.Build(vertices);

    // The bolt is two spindles, and its head is the furthest thing down the line.
    Assert::IsTrue(vertices.size() > Game::SPINDLE_VERTICES * 2);
    float furthestZ = 0.0f;
    for (std::size_t vertex = 0; vertex < Game::SPINDLE_VERTICES * 2; ++vertex)
    {
      furthestZ = std::max(furthestZ, vertices[vertex].position.z);
    }
    Assert::AreEqual(CHEST.z + BOLT_METERS_PER_SECOND * FRAME_SECONDS, furthestZ, 1.0e-3f);
  }

  TEST_METHOD(NoMoreBoltsAreKeptThanTheMost)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    std::vector<Game::CombatEvent> events;
    events.reserve(Game::MAX_BOLTS + 10);
    for (std::size_t shot = 0; shot < Game::MAX_BOLTS + 10; ++shot)
    {
      events.push_back(Fired(static_cast<Game::SoldierId>(shot + 2), Game::WeaponKind::PulseRifle));
    }
    effects.Play(events, {.own = PLAYER});
    Assert::IsTrue(effects.Bolts().size() == Game::MAX_BOLTS);
    Assert::IsTrue(effects.Flashes().size() == Game::MAX_FLASHES);
    // The oldest went to make room.
    Assert::IsTrue(effects.Bolts().back().source == static_cast<Game::SoldierId>(Game::MAX_BOLTS + 11));
  }

  TEST_METHOD(AShotWithNoDirectionStartsNothing)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle, CHEST, {})}, {.own = PLAYER});
    Assert::IsTrue(effects.Bolts().empty());
    Assert::IsTrue(effects.Flashes().empty());
  }

  TEST_METHOD(ABoltLeavesFromTheMuzzleAsDrawnAndJoinsTheServersLine)
  {
    const Game::Arena arena = LevelArena();
    Game::SoldierCast cast(TestRig());
    // A soldier at the middle of the field, facing +Z, drawn for a few frames so that its rifle is in its hands.
    const std::vector<Game::SoldierView> soldiers{Soldier(ENEMY, {100.0f, 0.0f, 100.0f})};
    for (int frame = 0; frame < 5; ++frame)
    {
      cast.Advance(FRAME_SECONDS, soldiers);
    }
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, {.own = PLAYER, .cast = &cast});

    // The flash is at the muzzle: in front of the chest, not at it.
    const Game::CombatEffects::Flash& flash = effects.Flashes()[0];
    const float fromChestMeters = XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&flash.position), XMLoadFloat3(&CHEST))));
    Assert::IsTrue(fromChestMeters > 0.2f);
    Assert::IsTrue(fromChestMeters < 2.0f);

    // The bolt starts there, and past the join it is on the line the server flies it along.
    const XMVECTOR start = Game::CombatEffects::BoltHead(effects.Bolts()[0]);
    Assert::AreEqual(flash.position.x, XMVectorGetX(start), 1.0e-4f);
    Assert::AreEqual(flash.position.y, XMVectorGetY(start), 1.0e-4f);
    Fly(effects, 12.0f);
    const XMVECTOR later = Game::CombatEffects::BoltHead(effects.Bolts()[0]);
    Assert::AreEqual(CHEST.x, XMVectorGetX(later), 1.0e-4f);
    Assert::AreEqual(CHEST.y, XMVectorGetY(later), 1.0e-4f);
    Assert::AreEqual(CHEST.z + 12.0f, XMVectorGetZ(later), 1.0e-2f);
  }

  TEST_METHOD(WithoutAnEyeNothingNamesATexture)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const std::vector<Game::SoldierView> soldiers{Soldier(ENEMY, {100.0f, 0.0f, 130.0f})};
    effects.Advance(FRAME_SECONDS, soldiers, PLAYER);
    effects.Play(
      std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle), Fired(PLAYER, Game::WeaponKind::Autorifle),
                  Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, {100.0f, 1.2f, 130.0f}),
                  Landed(Game::CombatEventKind::ShieldBroke, PLAYER, ENEMY, Game::WeaponKind::Autorifle, {100.0f, 1.2f, 130.0f})},
      {.own = PLAYER});
    effects.Advance(FRAME_SECONDS, soldiers, PLAYER);

    std::vector<Neuron::EffectVertex> vertices;
    effects.Build(vertices);
    Assert::IsFalse(vertices.empty());
    Assert::IsTrue(PlainVerticesOf(vertices) == vertices.size());
  }

  TEST_METHOD(AFlashIsItsFrontTwoSidesAndAGlow)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::Autorifle)}, {.own = PLAYER});

    std::vector<Neuron::EffectVertex> vertices;
    effects.Build(vertices, EYE);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::FlashFront) == Game::SHEET_VERTICES);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::FlashSide) == 2 * Game::SHEET_VERTICES);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::Glow) == Game::SHEET_VERTICES);
    // The tracer of the slug is the only thing left without a texture.
    Assert::IsTrue(PlainVerticesOf(vertices) == Game::BEAM_VERTICES);

    // The muzzle is where the side flash's texture starts, and the flame goes the way the shot went.
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      if (vertex.texture.z == Game::LayerOf(Game::EffectTexture::FlashSide))
      {
        Assert::AreEqual(CHEST.z + vertex.texture.x * Game::FLASH_SIDE_LENGTH_METERS, vertex.position.z, 1.0e-4f);
      }
    }
  }

  TEST_METHOD(TwoFlashesDoNotShowTheSameWayRound)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::Autorifle), Fired(ENEMY, Game::WeaponKind::Autorifle)}, {.own = PLAYER});
    Assert::IsTrue(effects.Flashes().size() == 2);
    Assert::IsTrue(std::abs(effects.Flashes()[0].turnRadians - effects.Flashes()[1].turnRadians) > 0.5f);
  }

  TEST_METHOD(ABoltKeepsItsBodyAndGainsAGlowThatFacesTheEye)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    Run(effects, 0.2f); // long enough for the flash to be gone

    std::vector<Neuron::EffectVertex> plain;
    effects.Build(plain);
    std::vector<Neuron::EffectVertex> vertices;
    effects.Build(vertices, EYE);
    Assert::IsTrue(plain.size() == 2 * Game::SPINDLE_VERTICES);
    Assert::IsTrue(vertices.size() == plain.size() + Game::SHEET_VERTICES);
    Assert::IsTrue(PlainVerticesOf(vertices) == plain.size());

    const XMVECTOR head = Game::CombatEffects::BoltHead(effects.Bolts()[0]);
    const XMVECTOR toEye = XMVector3Normalize(XMVectorSubtract(EYE, head));
    for (std::size_t index = plain.size(); index < vertices.size(); ++index)
    {
      Assert::AreEqual(Game::LayerOf(Game::EffectTexture::Glow), vertices[index].texture.z, 0.0f);
      Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Dot(XMVectorSubtract(XMLoadFloat3(&vertices[index].position), head), toEye)), 1.0e-4f);
    }
  }

  TEST_METHOD(AShieldAnswersWithItsCellsAndPlatingWithSparks)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    const XMFLOAT3 at{100.0f, 1.2f, 130.0f};
    std::vector<Game::SoldierView> soldiers{Soldier(ENEMY, {100.0f, 0.0f, 130.0f})};
    effects.Advance(FRAME_SECONDS, soldiers, PLAYER);
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at)}, {.own = PLAYER});

    std::vector<Neuron::EffectVertex> vertices;
    effects.Build(vertices, EYE);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::ShieldRipple) == Game::SHEET_VERTICES);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::Sparks) == 0);
    Assert::IsTrue(PlainVerticesOf(vertices) == 0);
    // The ripple is on the shooter's side of the point, not inside what was hit.
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      if (vertex.texture.z == Game::LayerOf(Game::EffectTexture::ShieldRipple))
      {
        Assert::IsTrue(vertex.position.z < at.z);
      }
    }

    Run(effects, Game::SHIELD_IMPACT_SECONDS + FRAME_SECONDS, soldiers);
    soldiers[0].shieldPoints = 0.0f;
    effects.Advance(FRAME_SECONDS, soldiers, PLAYER);
    effects.Play(std::vector{Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at)}, {.own = PLAYER});
    effects.Build(vertices, EYE);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::ShieldRipple) == 0);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::Sparks) == 3 * Game::SHEET_VERTICES);
  }

  TEST_METHOD(ABoltLightsWhatItFliesPastInTheColorOfItsSide)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    std::array<Neuron::PointLight, Neuron::MAX_POINT_LIGHTS> lights{};
    Assert::IsTrue(effects.Lights(lights, EYE) == 0);

    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    Run(effects, Game::FLASH_SECONDS + FRAME_SECONDS);
    Assert::IsTrue(effects.Lights(lights, EYE) == 1);
    XMFLOAT3 head{};
    XMStoreFloat3(&head, Game::CombatEffects::BoltHead(effects.Bolts().front()));
    Assert::AreEqual(head.z, lights[0].placeMeters.z, 0.001f);
    Assert::IsTrue(lights[0].color.y > lights[0].color.x && lights[0].color.x > lights[0].color.z);
  }

  TEST_METHOD(AFlashLightsAndGoesOut)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    std::array<Neuron::PointLight, Neuron::MAX_POINT_LIGHTS> lights{};
    effects.Play(std::vector{Fired(ENEMY, Game::WeaponKind::Autorifle)}, {.own = PLAYER});
    effects.Advance(0.25f * Game::FLASH_SECONDS, {}, PLAYER);
    const std::size_t early = effects.Lights(lights, EYE);
    const float bright = lights[0].color.x;
    effects.Advance(0.5f * Game::FLASH_SECONDS, {}, PLAYER);
    Assert::IsTrue(early >= 1 && effects.Lights(lights, EYE) >= 1);
    Assert::IsTrue(lights[0].color.x < bright);
    Run(effects, 1.0f);
    Assert::IsTrue(effects.Lights(lights, EYE) == 0);
  }

  TEST_METHOD(OfTooManyLightsTheNearestAreKept)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    std::vector<Game::CombatEvent> events;
    for (int shot = 0; shot < 20; ++shot)
    {
      const XMFLOAT3 at{100.0f, 1.2f, 180.0f - 4.0f * static_cast<float>(shot)};
      events.push_back(Landed(Game::CombatEventKind::Hit, PLAYER, ENEMY, Game::WeaponKind::Autorifle, at));
    }
    effects.Play(events, {.own = PLAYER});
    std::array<Neuron::PointLight, Neuron::MAX_POINT_LIGHTS> lights{};
    Assert::IsTrue(effects.Lights(lights, EYE) == lights.size());
    // The last of them was the nearest, and each is a little on the shooter's side of what it hit.
    Assert::AreEqual(103.7f, lights.front().placeMeters.z, 0.01f);
    Assert::IsTrue(std::ranges::is_sorted(lights, {}, [](const Neuron::PointLight& _light) { return _light.placeMeters.z; }));

    // An eye that is far off has none of it.
    Assert::IsTrue(effects.Lights(lights, XMVectorSet(100.0f, 3.0f, -200.0f, 0.0f)) == 0);
  }

  TEST_METHOD(BoltsAreBuiltFirstWithTexturesToo)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Play(std::vector{Fired(PLAYER, Game::WeaponKind::Autorifle), Fired(PLAYER, Game::WeaponKind::PulseRifle)}, {.own = PLAYER});
    effects.Advance(FRAME_SECONDS, {}, PLAYER);

    std::vector<Neuron::EffectVertex> vertices{Neuron::EffectVertex{}};
    effects.Build(vertices, EYE);
    // What the list held is replaced, and the bolt's two spindles and its glow lead.
    Assert::IsTrue(vertices.size() > 2 * Game::SPINDLE_VERTICES + Game::SHEET_VERTICES);
    Assert::IsTrue(PlainVerticesOf({vertices.begin(), vertices.begin() + 2 * Game::SPINDLE_VERTICES}) == 2 * Game::SPINDLE_VERTICES);
    Assert::AreEqual(Game::LayerOf(Game::EffectTexture::Glow), vertices[2 * Game::SPINDLE_VERTICES].texture.z, 0.0f);
  }

  TEST_METHOD(ADashStartsWithABloomBehindItsRing)
  {
    const Game::Arena arena = LevelArena();
    Game::CombatEffects effects(arena);
    effects.Advance(FRAME_SECONDS, std::vector{Soldier(ENEMY, {100.0f, 0.0f, 100.0f})}, PLAYER);
    effects.Advance(FRAME_SECONDS, std::vector{Soldier(ENEMY, {100.0f, 0.0f, 100.4f}, 90.0f, 110.0f, true)}, PLAYER);

    std::vector<Neuron::EffectVertex> vertices;
    effects.Build(vertices, EYE);
    Assert::IsTrue(VerticesOf(vertices, Game::EffectTexture::Glow) == Game::SHEET_VERTICES);
    Assert::IsTrue(PlainVerticesOf(vertices) == Game::RING_VERTICES + Game::BEAM_VERTICES);
  }
};

} // namespace GameAppTests
