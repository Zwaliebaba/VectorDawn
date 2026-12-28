#include "pch.h"

#include "Arena.h"
#include "DangerSound.h"
#include "Protocol.h"
#include "SiteKit.h"
#include "SoundVoices.h"
#include "Tuning.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 7;
constexpr Game::SoldierId OTHER_BODY = 8;
constexpr float FABRICATOR_X_METERS = 60.0f;
constexpr float FABRICATOR_Z_METERS = 100.0f;

// Level ground, a generator to the north, one to the east and one to the south of its middle, and a fabricator to the west.
[[nodiscard]] Game::Arena DangerLand()
{
  std::vector<Game::SitePlacement> pieces;
  Game::Arena::SiteDesc station{.kit = Game::SiteKitKind::Station, .xMeters = 100.0f, .padMeters = 0.0f, .zMeters = 100.0f};
  station.feeds = {{.xMeters = 100.0f, .zMeters = 140.0f}, {.xMeters = 140.0f, .zMeters = 100.0f}, {.xMeters = 100.0f, .zMeters = 60.0f}};
  for (const Game::Arena::FeedDesc& feed : station.feeds)
  {
    const std::vector<Game::SitePlacement> placed = Game::PlaceGenerator(feed.xMeters, 0.0f, feed.zMeters);
    pieces.insert(pieces.end(), placed.begin(), placed.end());
  }
  pieces.push_back({.kind = Game::SitePieceKind::Fabricator, .xMeters = FABRICATOR_X_METERS, .zMeters = FABRICATOR_Z_METERS});
  Game::Arena land(Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), {}, std::move(pieces));
  land.SetSites({station});
  return land;
}

// Ears in the middle of the land that look north, along +Z.
[[nodiscard]] Neuron::SoundListener Ears()
{
  Neuron::SoundListener ears;
  ears.positionMeters = {100.0f, Game::EAR_HEIGHT_METERS, 100.0f};
  return ears;
}

[[nodiscard]] Game::OrderBoard OrderOf(Game::OrderKind _kind)
{
  Game::OrderBoard board;
  board.stage = Game::OrderStage::Out;
  board.active = {.kind = _kind, .site = 0, .strength = 3, .reward = 300};
  if (_kind == Game::OrderKind::Recover)
  {
    board.caseState = Game::CaseState::AtSite;
  }
  return board;
}

[[nodiscard]] Game::OrderBoard WithCase(Game::OrderBoard _board, Game::CaseState _state)
{
  _board.caseState = _state;
  return _board;
}

[[nodiscard]] Game::OrderBoard WithGenerators(Game::OrderBoard _board, std::uint8_t _running, std::uint8_t _atRisk)
{
  _board.feedsDone = _running;
  _board.feedsAtRisk = _atRisk;
  return _board;
}

// A client that is told of one board after another.
struct Client
{
  Game::Arena land = DangerLand();
  Game::DangerSounds sounds;
  Game::PackRelease pack;
  Game::SoldierId own = PLAYER;
  bool isAlive = true;

  std::vector<Game::SoundCue> Step(const Game::OrderBoard& _board, const Neuron::SoundListener& _ears = Ears())
  {
    std::vector<Game::SoundCue> cues;
    sounds.Follow({.board = &_board, .pack = pack, .own = own, .isAlive = isAlive, .secondsPassed = Game::TICK_SECONDS}, land, _ears,
                  Game::SoundTable{}, cues);
    return cues;
  }

  // Every cue of the same board held for a while.
  std::vector<Game::SoundCue> Hold(const Game::OrderBoard& _board, float _seconds)
  {
    std::vector<Game::SoundCue> all;
    for (int tick = 0; tick < static_cast<int>(_seconds / Game::TICK_SECONDS + 0.5f); ++tick)
    {
      const std::vector<Game::SoundCue> cues = Step(_board);
      all.insert(all.end(), cues.begin(), cues.end());
    }
    return all;
  }
};

[[nodiscard]] bool IsOnly(const std::vector<Game::SoundCue>& _cues, Game::SoundUse _use)
{
  return _cues.size() == 1 && _cues[0].sound == _use;
}

} // namespace

TEST_CLASS(DangerSoundTests)
{
public:
  TEST_METHOD(TheCaseIsHeardToLatchAndToComeOffOnceEachAndFlat)
  {
    Client client;
    const Game::OrderBoard lies = OrderOf(Game::OrderKind::Recover);
    Assert::IsTrue(client.Hold(lies, 0.5f).empty());
    const std::vector<Game::SoundCue> latched = client.Step(WithCase(lies, Game::CaseState::Carried));
    Assert::IsTrue(IsOnly(latched, Game::SoundUse::CaseLatched));
    Assert::IsFalse(latched[0].placed);
    // The same board again, as when it is sent again for the money or read again in the next step.
    Assert::IsTrue(client.Hold(WithCase(lies, Game::CaseState::Carried), 2.0f).empty());
    const std::vector<Game::SoundCue> released = client.Step(WithCase(lies, Game::CaseState::Down));
    Assert::IsTrue(IsOnly(released, Game::SoundUse::CaseReleased));
    Assert::IsFalse(released[0].placed);
    Assert::IsTrue(client.Hold(WithCase(lies, Game::CaseState::Down), 2.0f).empty());
    // Lifted from where it was put down it latches again.
    Assert::IsTrue(IsOnly(client.Step(WithCase(lies, Game::CaseState::Carried)), Game::SoundUse::CaseLatched));
    // Lifted and put down between two boards: it was never seen in the hands, so nothing came off them.
    Client late;
    (void)late.Step(lies);
    Assert::IsTrue(late.Step(WithCase(lies, Game::CaseState::Down)).empty());
    // Neither is as loud as the player's own shield breaking, so neither takes its voice.
    Assert::IsTrue(latched[0].flat.volume < Game::FALL_VOLUME && released[0].flat.volume < Game::FALL_VOLUME);
  }

  TEST_METHOD(WhoeverComesHearsNothingOfWhatIsAlreadySo)
  {
    // Joining or reconnecting: the first board there is, or an empty one before it.
    const Game::OrderBoard carried = WithCase(OrderOf(Game::OrderKind::Recover), Game::CaseState::Carried);
    const Game::OrderBoard attacked = WithGenerators(OrderOf(Game::OrderKind::Restart), 0b011, 0b001);
    for (const Game::OrderBoard& board : {carried, attacked})
    {
      for (const bool emptyFirst : {false, true})
      {
        Client client;
        client.pack = {.isOut = true, .xMeters = FABRICATOR_X_METERS, .zMeters = FABRICATOR_Z_METERS};
        if (emptyFirst)
        {
          Assert::IsTrue(client.Step(Game::OrderBoard{}).empty());
        }
        Assert::IsTrue(client.Hold(board, 5.0f).empty());
      }
    }
    // The same client let in again, as another soldier.
    Client client;
    (void)client.Step(OrderOf(Game::OrderKind::Recover));
    client.own = OTHER_BODY;
    Assert::IsTrue(client.Hold(carried, 1.0f).empty());
    Assert::IsTrue(IsOnly(client.Step(WithCase(carried, Game::CaseState::Down)), Game::SoundUse::CaseReleased));
  }

  TEST_METHOD(AnOrderThatIsTakenOrEndsMakesNoSound)
  {
    Client client;
    const Game::OrderBoard lies = OrderOf(Game::OrderKind::Recover);
    Assert::IsTrue(client.Step(Game::OrderBoard{}).empty());
    Assert::IsTrue(client.Step(lies).empty());
    (void)client.Step(WithCase(lies, Game::CaseState::Carried));
    // Brought home: the case is gone, and nobody put it down.
    Game::OrderBoard home;
    home.completed = 1;
    Assert::IsTrue(client.Step(home).empty());
    // The next one asks for the same, and two boards came as one: the case of the last is not this one's.
    Game::OrderBoard next = WithCase(lies, Game::CaseState::Down);
    Client quick;
    (void)quick.Step(lies);
    (void)quick.Step(WithCase(lies, Game::CaseState::Carried));
    next.completed = 1;
    Assert::IsTrue(quick.Step(next).empty());
  }

  TEST_METHOD(WhoeverFallsHearsNoneOfThem)
  {
    Client client;
    const Game::OrderBoard runs = WithGenerators(OrderOf(Game::OrderKind::Restart), 0b111, 0);
    (void)client.Step(runs);
    client.isAlive = false;
    Assert::IsTrue(client.Hold(WithGenerators(runs, 0b111, 0b010), 3.0f).empty());
    Client carrier;
    const Game::OrderBoard lies = OrderOf(Game::OrderKind::Recover);
    (void)carrier.Step(lies);
    carrier.isAlive = false;
    carrier.pack.isOut = true;
    Assert::IsTrue(carrier.Step(WithCase(lies, Game::CaseState::Carried)).empty());
    Assert::IsTrue(carrier.Step(WithCase(lies, Game::CaseState::Down)).empty());
    // Dying fails the order, and the board that says so is as silent.
    Game::OrderBoard failed;
    failed.failed = 1;
    Assert::IsTrue(carrier.Step(failed).empty());
    carrier.isAlive = true;
    Assert::IsTrue(carrier.Step(failed).empty());
  }

  TEST_METHOD(AGeneratorWarnsAtOnceAndCalmlyForAsLongAsItIsBeingShutOff)
  {
    Client client;
    const Game::OrderBoard runs = WithGenerators(OrderOf(Game::OrderKind::Restart), 0b111, 0);
    Assert::IsTrue(client.Hold(runs, 1.0f).empty());
    const Game::OrderBoard attacked = WithGenerators(runs, 0b111, 0b010);
    const std::vector<Game::SoundCue> first = client.Step(attacked);
    Assert::IsTrue(IsOnly(first, Game::SoundUse::GeneratorAttacked));
    Assert::IsTrue(first[0].placed);
    Assert::AreEqual(140.0f, first[0].emitter.positionMeters.x);
    Assert::AreEqual(100.0f, first[0].emitter.positionMeters.z);
    // It takes three seconds to shut one off: that is one more warning.
    Assert::AreEqual(static_cast<std::size_t>(1), client.Hold(attacked, 3.0f - Game::TICK_SECONDS).size());
    Assert::IsTrue(first[0].emitter.priority == Game::WARNING_PRIORITY);
    // One that does not run cannot be shut off, whatever the board says.
    Client confused;
    (void)confused.Step(runs);
    Assert::IsTrue(confused.Step(WithGenerators(runs, 0b101, 0b010)).empty());
    // Off, or saved: silence either way.
    Assert::IsTrue(client.Hold(WithGenerators(runs, 0b101, 0), 5.0f).empty());
  }

  TEST_METHOD(ASoldierThatStepsAwayAndBackDoesNotWarnSooner)
  {
    Client client;
    const Game::OrderBoard runs = WithGenerators(OrderOf(Game::OrderKind::Restart), 0b111, 0);
    const Game::OrderBoard attacked = WithGenerators(runs, 0b111, 0b001);
    (void)client.Step(runs);
    std::size_t warnings = 0;
    const int ticks = static_cast<int>(2.0f * Game::GENERATOR_ATTACKED_EVERY_SECONDS / Game::TICK_SECONDS) - 2;
    for (int tick = 0; tick < ticks; ++tick)
    {
      warnings += client.Step(tick % 2 == 0 ? attacked : runs).size();
    }
    Assert::AreEqual(static_cast<std::size_t>(2), warnings);
    // Another generator is another warning, at once.
    Assert::IsTrue(IsOnly(client.Step(WithGenerators(runs, 0b111, 0b100)), Game::SoundUse::GeneratorAttacked));
  }

  TEST_METHOD(ThePackIsHeardFromItsFabricatorOnTheFirstLiftOnly)
  {
    // Against the contract that ADR-109 asks for: nothing fills it in yet.
    Client client;
    const Game::OrderBoard lies = OrderOf(Game::OrderKind::Recover);
    const Game::OrderBoard carried = WithCase(lies, Game::CaseState::Carried);
    (void)client.Step(lies);
    client.pack = {.isOut = true, .xMeters = FABRICATOR_X_METERS, .zMeters = FABRICATOR_Z_METERS};
    const std::vector<Game::SoundCue> lifted = client.Step(carried);
    Assert::AreEqual(static_cast<std::size_t>(2), lifted.size());
    Assert::IsTrue(lifted[0].sound == Game::SoundUse::CaseLatched && lifted[1].sound == Game::SoundUse::PrinterActivation);
    Assert::IsTrue(lifted[1].placed && lifted[1].emitter.priority == Game::WARNING_PRIORITY);
    // At the fabricator, over its walls.
    Assert::IsTrue(std::abs(lifted[1].emitter.positionMeters.x - FABRICATOR_X_METERS) < 5.0f);
    Assert::IsTrue(std::abs(lifted[1].emitter.positionMeters.z - FABRICATOR_Z_METERS) < 5.0f);
    Assert::IsTrue(lifted[1].emitter.positionMeters.y > 4.0f);
    // It is out until the order ends, and is not released again.
    Assert::IsTrue(client.Hold(carried, 3.0f).empty());
    Assert::IsTrue(IsOnly(client.Step(WithCase(lies, Game::CaseState::Down)), Game::SoundUse::CaseReleased));
    Assert::IsTrue(IsOnly(client.Step(carried), Game::SoundUse::CaseLatched));
  }

  TEST_METHOD(WithoutThePlaceOfThePackNothingIsMadeUp)
  {
    Client client;
    const Game::OrderBoard lies = OrderOf(Game::OrderKind::Recover);
    (void)client.Step(lies);
    Assert::IsTrue(IsOnly(client.Step(WithCase(lies, Game::CaseState::Carried)), Game::SoundUse::CaseLatched));
  }

  TEST_METHOD(AWarningSaysWhichWayTheDangerIs)
  {
    // Ears in the middle that look north. The generators are ahead, to the right and behind, and the fabricator is to the left.
    const Game::OrderBoard runs = WithGenerators(OrderOf(Game::OrderKind::Restart), 0b111, 0);
    const auto headOf = [&runs](std::uint8_t _atRisk)
    {
      Client client;
      (void)client.Step(runs);
      const std::vector<Game::SoundCue> cues = client.Step(WithGenerators(runs, 0b111, _atRisk));
      Assert::IsTrue(IsOnly(cues, Game::SoundUse::GeneratorAttacked));
      return Neuron::HeadSpaceOf(Ears(), DirectX::XMLoadFloat3(&cues[0].emitter.positionMeters));
    };
    Assert::IsTrue(headOf(0b001).z < -39.0f); // -Z is ahead for the effect
    Assert::IsTrue(headOf(0b010).x > 39.0f);
    Assert::IsTrue(headOf(0b100).z > 39.0f);

    Client client;
    const Game::OrderBoard lies = OrderOf(Game::OrderKind::Recover);
    (void)client.Step(lies);
    client.pack = {.isOut = true, .xMeters = FABRICATOR_X_METERS, .zMeters = FABRICATOR_Z_METERS};
    const std::vector<Game::SoundCue> cues = client.Step(WithCase(lies, Game::CaseState::Carried));
    Assert::IsTrue(Neuron::PanOf(Ears(), DirectX::XMLoadFloat3(&cues.back().emitter.positionMeters)) < -0.7f);
  }

  TEST_METHOD(AWarningFadesWithDistanceAndIsNoCueWhereItCannotBeHeard)
  {
    const Game::OrderBoard runs = WithGenerators(OrderOf(Game::OrderKind::Restart), 0b111, 0);
    Neuron::SoundListener farOff = Ears();
    farOff.positionMeters.x = 140.0f + Game::GENERATOR_ATTACKED_FALLOFF.silentMeters + 1.0f;
    Client client;
    (void)client.Step(runs, farOff);
    Assert::IsTrue(client.Step(WithGenerators(runs, 0b111, 0b010), farOff).empty());
    // From one end of the island to the other it is still a tenth of itself or little less.
    Assert::IsTrue(Neuron::GainAt(Game::GENERATOR_ATTACKED_FALLOFF, 130.0f) > 0.1f);
    // The farthest fabricator on the deployed land is 262 m from its case.
    Assert::IsTrue(Neuron::GainAt(Game::PRINTER_ACTIVATION_FALLOFF, 262.0f) > 0.15f);
  }

  TEST_METHOD(AWarningTakesAVoiceFromAShotAndNeverFromARaspOrABreakingShield)
  {
    std::array<Neuron::VoiceUse, 24> voices;
    voices.fill({.busy = true, .priority = Game::FALL_PRIORITY, .loudness = 0.01f, .order = 1});
    Assert::IsFalse(Neuron::ChooseVoice(voices, Game::WARNING_PRIORITY, 1.0f).has_value());
    voices[5] = {.busy = true, .priority = Game::SHOT_PRIORITY, .loudness = 0.9f, .order = 2};
    Assert::IsTrue(Neuron::ChooseVoice(voices, Game::WARNING_PRIORITY, 0.05f) == std::optional<std::size_t>(5));
    // And a rasp takes one from a warning, however far off it is.
    voices[5] = {.busy = true, .priority = Game::WARNING_PRIORITY, .loudness = 1.0f, .order = 2};
    Assert::IsTrue(Neuron::ChooseVoice(voices, Game::FALL_PRIORITY, 0.01f) == std::optional<std::size_t>(5));
  }

  TEST_METHOD(TheCaseAndTheGeneratorsAreReadOffTheBoardAsItCrossesTheWire)
  {
    Client client;
    const auto sent = [](const Game::OrderBoard& _board)
    {
      std::vector<std::byte> bytes;
      Game::Encode(Game::BoardMessage{.board = _board}, bytes);
      Game::BoardMessage message;
      Assert::IsTrue(Game::Decode(bytes, message));
      return message.board;
    };
    const Game::OrderBoard lies = OrderOf(Game::OrderKind::Recover);
    (void)client.Step(sent(lies));
    Assert::IsTrue(IsOnly(client.Step(sent(WithCase(lies, Game::CaseState::Carried))), Game::SoundUse::CaseLatched));
    Client station;
    const Game::OrderBoard runs = WithGenerators(OrderOf(Game::OrderKind::Restart), 0b001, 0);
    (void)station.Step(sent(runs));
    Assert::IsTrue(IsOnly(station.Step(sent(WithGenerators(runs, 0b001, 0b001))), Game::SoundUse::GeneratorAttacked));
  }
};

} // namespace GameAppTests
