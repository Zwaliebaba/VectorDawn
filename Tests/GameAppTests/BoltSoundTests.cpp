#include "pch.h"

#include "BoltSound.h"

#include "CombatEffects.h"
#include "SoundCue.h"
#include "Weapon.h"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 7;
constexpr Game::SoldierId FOE = 9;
constexpr float TOLERANCE = 0.0001f;

// Ears at the middle of the world, looking along +Z.
constexpr Neuron::SoundListener LISTENER{};

// A bolt on the server's line (past the stretch where it is drawn leaving the muzzle), flying along +X
// and passing `_aheadMeters` in front of the ears. It started 40 m to the left and has flown `_flownMeters`.
[[nodiscard]] Game::CombatEffects::Bolt BoltPassing(std::uint32_t _serial, Game::SoldierId _source, float _flownMeters,
                                                    float _aheadMeters = 2.0f)
{
  Game::CombatEffects::Bolt bolt;
  bolt.origin = {-40.0f, 0.0f, _aheadMeters};
  bolt.direction = {1.0f, 0.0f, 0.0f};
  bolt.drawnMeters = _flownMeters;
  bolt.wireMeters = _flownMeters;
  bolt.endMeters = 60.0f;
  bolt.serial = _serial;
  bolt.source = _source;
  bolt.hostile = _source != PLAYER;
  return bolt;
}

[[nodiscard]] std::vector<Game::BoltSoundChange> Follow(Game::BoltSounds& _sounds, const std::vector<Game::CombatEffects::Bolt>& _bolts)
{
  std::vector<Game::BoltSoundChange> changes;
  _sounds.Follow(_bolts, PLAYER, LISTENER, Game::SoundTable{}, changes);
  return changes;
}

} // namespace

TEST_CLASS(BoltSoundTests)
{
public:
  TEST_METHOD(ABoltOfAnotherSoldierHumsWhereItIsDrawn)
  {
    Game::BoltSounds sounds;
    const std::vector<Game::BoltSoundChange> changes = Follow(sounds, {BoltPassing(5, FOE, 30.0f)});
    Assert::AreEqual(std::size_t{1}, changes.size());
    Assert::IsTrue(changes[0].kind == Game::BoltSoundKind::Hum);
    Assert::AreEqual(std::uint32_t{5}, changes[0].serial);
    Assert::AreEqual(-10.0f, changes[0].emitter.positionMeters.x, TOLERANCE);
    Assert::AreEqual(2.0f, changes[0].emitter.positionMeters.z, TOLERANCE);
  }

  TEST_METHOD(TheHumMovesAtTheSpeedOfTheBoltSoThatItsPitchShifts)
  {
    Game::BoltSounds sounds;
    const std::vector<Game::BoltSoundChange> changes = Follow(sounds, {BoltPassing(5, FOE, 30.0f)});
    Assert::AreEqual(Game::PULSE_RIFLE.boltMetersPerSecond, changes[0].emitter.velocityMetersPerSecond.x, TOLERANCE);
    Assert::AreEqual(0.0f, changes[0].emitter.velocityMetersPerSecond.z, TOLERANCE);
    // Coming: higher. The same bolt once it has passed: lower.
    Assert::IsTrue(Neuron::DopplerOf(LISTENER, changes[0].emitter) > 1.2f);
    const std::vector<Game::BoltSoundChange> later = Follow(sounds, {BoltPassing(5, FOE, 50.0f)});
    Assert::IsTrue(Neuron::DopplerOf(LISTENER, later[0].emitter) < 0.85f);
  }

  TEST_METHOD(ThePlayersOwnBoltsDoNotHum)
  {
    Game::BoltSounds sounds;
    Assert::AreEqual(std::size_t{0}, Follow(sounds, {BoltPassing(5, PLAYER, 30.0f)}).size());
  }

  TEST_METHOD(ABoltTooFarOffToHearDoesNotHum)
  {
    Game::BoltSounds sounds;
    Assert::AreEqual(std::size_t{0}, Follow(sounds, {BoltPassing(5, FOE, 30.0f, 60.0f)}).size());
  }

  TEST_METHOD(EachBoltInFlightHumsUnderItsOwnNumber)
  {
    Game::BoltSounds sounds;
    const std::vector<Game::BoltSoundChange> changes = Follow(sounds, {BoltPassing(5, FOE, 30.0f), BoltPassing(6, FOE, 20.0f)});
    Assert::AreEqual(std::size_t{2}, changes.size());
    Assert::AreEqual(std::uint32_t{5}, changes[0].serial);
    Assert::AreEqual(std::uint32_t{6}, changes[1].serial);
  }

  TEST_METHOD(ASpentBoltNoLongerHums)
  {
    Game::BoltSounds sounds;
    static_cast<void>(Follow(sounds, {BoltPassing(5, FOE, 30.0f)}));
    Game::CombatEffects::Bolt spent = BoltPassing(5, FOE, 35.0f);
    spent.spent = true;
    Assert::AreEqual(std::size_t{0}, Follow(sounds, {spent}).size());
  }

  TEST_METHOD(ABoltThatEndsOnSomethingSolidStrikesThereOnce)
  {
    Game::BoltSounds sounds;
    Game::CombatEffects::Bolt bolt = BoltPassing(5, FOE, 30.0f);
    bolt.endMeters = 36.0f;
    bolt.endsOnSurface = true;
    static_cast<void>(Follow(sounds, {bolt}));
    bolt.drawnMeters = 36.0f;
    bolt.spent = true;
    const std::vector<Game::BoltSoundChange> changes = Follow(sounds, {bolt});
    Assert::AreEqual(std::size_t{1}, changes.size());
    Assert::IsTrue(changes[0].kind == Game::BoltSoundKind::Strike);
    Assert::AreEqual(-4.0f, changes[0].emitter.positionMeters.x, TOLERANCE);
    // It is kept a while longer, spent: that is not a second strike.
    Assert::AreEqual(std::size_t{0}, Follow(sounds, {bolt}).size());
  }

  TEST_METHOD(ThePlayersOwnBoltStrikesToo)
  {
    Game::BoltSounds sounds;
    Game::CombatEffects::Bolt bolt = BoltPassing(5, PLAYER, 30.0f);
    bolt.endMeters = 36.0f;
    bolt.endsOnSurface = true;
    static_cast<void>(Follow(sounds, {bolt}));
    bolt.drawnMeters = 36.0f;
    bolt.spent = true;
    const std::vector<Game::BoltSoundChange> changes = Follow(sounds, {bolt});
    Assert::AreEqual(std::size_t{1}, changes.size());
    Assert::IsTrue(changes[0].kind == Game::BoltSoundKind::Strike);
  }

  TEST_METHOD(ABoltThatDiesAtItsReachOrStopsOnASoldierDoesNotStrike)
  {
    Game::BoltSounds sounds;
    // At its reach, with nothing solid there.
    Game::CombatEffects::Bolt atReach = BoltPassing(5, FOE, 55.0f);
    static_cast<void>(Follow(sounds, {atReach}));
    atReach.drawnMeters = 60.0f;
    atReach.spent = true;
    Assert::AreEqual(std::size_t{0}, Follow(sounds, {atReach}).size());

    // Stopped by a soldier, short of the cover it would have ended on.
    Game::CombatEffects::Bolt stopped = BoltPassing(6, FOE, 30.0f);
    stopped.endMeters = 50.0f;
    stopped.endsOnSurface = true;
    static_cast<void>(Follow(sounds, {stopped}));
    stopped.drawnMeters = 33.0f;
    stopped.spent = true;
    Assert::AreEqual(std::size_t{0}, Follow(sounds, {stopped}).size());
  }

  TEST_METHOD(ABoltFirstSeenSpentDoesNotStrike)
  {
    Game::BoltSounds sounds;
    Game::CombatEffects::Bolt bolt = BoltPassing(5, FOE, 36.0f);
    bolt.endMeters = 36.0f;
    bolt.endsOnSurface = true;
    bolt.spent = true;
    Assert::AreEqual(std::size_t{0}, Follow(sounds, {bolt}).size());
  }
};

} // namespace GameAppTests
