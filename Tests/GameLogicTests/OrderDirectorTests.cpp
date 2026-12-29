#include "pch.h"

#include "OrderDirector.h"

#include "GroundFile.h"
#include "SiteKit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

// Level land 400 meters across with a hub in one corner and four pads well away from it and from each other.
Game::Arena OrderLand()
{
  return Game::MakeLandscapeArena(
    Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
    Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 300 0\nPad.003 300 300 0\nPad.004 180 200 0\n"));
}

// The same land with a nest and nothing else to clear.
Game::Arena NestLand()
{
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces("Hub 60 60 0\nNest.001 300 300 1\n"));
}

// The same land with one site far off and a printer that only the gate leads to.
Game::Arena PrinterLand()
{
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 500, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces("Hub 60 60 0\nPad.001 900 60 0\nPrinter.002 300 300 1\nGate.002 300 238 0\n"
                                                    "Feed.001 240 320 0\nFeed.002 360 320 0\nFeed.003 262 262 0\n"));
}

// The same land with a station, and with both when the printer is asked for as well.
Game::Arena StationLand(bool _withPrinter = false)
{
  std::string places = "Hub 60 60 0\nPad.001 900 60 0\nStation.003 700 300 2\nGate.003 700 238 0\n"
                       "Generator.001 640 320 1\nGenerator.002 760 320 3\nGenerator.003 700 362 0\n";
  if (_withPrinter)
  {
    places += "Printer.002 300 300 1\nGate.002 300 238 0\nFeed.001 240 320 0\n";
  }
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 500, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces(places));
}

// The same land with a fabricator on the way home from the first pad, which is the one pad near the hub.
Game::Arena RecoverLand()
{
  return Game::MakeLandscapeArena(
    Game::Heightfield::Flat({.cellsX = 500, .cellsZ = 500, .spacingMeters = 2.0f}, 0.0f),
    Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 520 0\nPad.003 800 800 0\nFabricator.001 180 70 0\n"));
}

// Orders played by a test: it stands the player where it likes and fells whom it likes.
struct Outing
{
  explicit Outing(const Game::OrderTuning& _tuning = {}, const Game::Arena& _land = OrderLand())
    : simulation(_land),
      player(simulation.Spawn(simulation.World().Start().xMeters, simulation.World().Start().zMeters, 0.0f)),
      director(player, simulation.World(), _tuning)
  {
  }

  void Run(int _ticks)
  {
    for (int tick = 0; tick < _ticks; ++tick)
    {
      director.Step(simulation);
      simulation.Step();
    }
  }

  void StandAtTerminal()
  {
    const Game::Arena::HubDesc hub = simulation.World().Hub();
    // Two meters in front of it, toward the middle of the hub.
    const float towardX = hub.xMeters - hub.terminalXMeters;
    const float towardZ = hub.zMeters - hub.terminalZMeters;
    const float length = std::hypot(towardX, towardZ);
    simulation.Place(player, hub.terminalXMeters + towardX / length * 2.0f, hub.terminalZMeters + towardZ / length * 2.0f);
  }

  // Take the offer at `_index` from the terminal, and say which it was.
  Game::OrderOffer TakeAtTerminal(std::size_t _index = 0)
  {
    StandAtTerminal();
    const Game::OrderOffer offer = director.Board().offers[_index];
    Assert::IsTrue(director.Take(_index, offer, simulation));
    return offer;
  }

  // Where on the board the strongest offer stands.
  [[nodiscard]] std::size_t Strongest() const
  {
    const Game::OrderBoard& board = director.Board();
    std::size_t strongest = 0;
    for (std::size_t offer = 1; offer < Game::BOARD_OFFERS; ++offer)
    {
      if (board.offers[offer].strength > board.offers[strongest].strength)
      {
        strongest = offer;
      }
    }
    return strongest;
  }

  [[nodiscard]] const Game::Arena::SiteDesc& SiteOf(const Game::OrderOffer& _offer) const
  {
    return simulation.World().Sites()[_offer.site];
  }

  void FellGarrison()
  {
    for (const Game::SoldierId id : director.Garrison())
    {
      simulation.Restore(id, 0.0f);
    }
  }

  [[nodiscard]] float MetersFromHub() const
  {
    const Game::Soldier* body = simulation.Find(player);
    const Game::Arena::HubDesc hub = simulation.World().Hub();
    return std::hypot(body->motion.feet.x - hub.xMeters, body->motion.feet.z - hub.zMeters);
  }

  // Take the Recover order the board of `RecoverLand` opens with, and stand at its case.
  Game::OrderOffer TakeRecover()
  {
    const Game::OrderOffer offer = TakeAtTerminal(0);
    Assert::IsTrue(offer.kind == Game::OrderKind::Recover);
    simulation.Place(player, director.Board().caseXMeters + 1.0f, director.Board().caseZMeters);
    return offer;
  }

  void StandAtGate(const Game::Arena::GateDesc& _gate)
  {
    simulation.Place(player, _gate.xMeters, _gate.zMeters);
  }

  [[nodiscard]] const Game::Arena::SiteDesc& Printer() const
  {
    const std::vector<Game::Arena::SiteDesc>& sites = simulation.World().Sites();
    return *std::ranges::find(sites, Game::SiteKitKind::Printer, &Game::Arena::SiteDesc::kit);
  }

  [[nodiscard]] const Game::Arena::SiteDesc& Station() const
  {
    const std::vector<Game::Arena::SiteDesc>& sites = simulation.World().Sites();
    return *std::ranges::find(sites, Game::SiteKitKind::Station, &Game::Arena::SiteDesc::kit);
  }

  // Through the gate of the hub to the station.
  void GoToStation()
  {
    StandAtGate(*simulation.World().Hub().gate);
    Run(1);
    Assert::IsTrue(director.Board().stage == Game::OrderStage::Out && director.Board().active.kind == Game::OrderKind::Restart);
  }

  // Through the gate of the hub to the printer.
  void GoToPrinter()
  {
    StandAtGate(*simulation.World().Hub().gate);
    Run(1);
    Assert::IsTrue(director.Board().stage == Game::OrderStage::Out && director.Board().active.kind == Game::OrderKind::Shutdown);
  }

  // Cut one feed, with a player nothing hurts for as long as it takes.
  void Cut(const Game::Arena::FeedDesc& _feed, int _ticks)
  {
    for (int tick = 0; tick < _ticks; ++tick)
    {
      simulation.Place(player, _feed.xMeters, _feed.zMeters - 2.0f);
      simulation.Restore(player);
      Run(1);
    }
  }

  [[nodiscard]] std::size_t Standing() const
  {
    return static_cast<std::size_t>(std::ranges::count_if(simulation.Soldiers(), [this](const Game::Soldier& _soldier)
                                                          { return _soldier.id != player && Game::IsAlive(_soldier.vitals); }));
  }

  Game::Simulation simulation;
  Game::SoldierId player;
  Game::OrderDirector director;
};

} // namespace

TEST_CLASS(OrderDirectorTests)
{
public:
  TEST_METHOD(AGarrisonSpendsTheBudgetOfItsStrength)
  {
    // A runner costs 1 and a rifleman 2 (Design/04-first-outing.md, section 4).
    const std::uint32_t budgets[] = {4, 6, 9, 12, 16};
    for (std::uint8_t strength = 1; strength <= 5; ++strength)
    {
      const Game::GarrisonDesc garrison = Game::GarrisonOf(strength);
      Assert::IsTrue(garrison.riflemen * 2 + garrison.runners == budgets[strength - 1]);
    }
    // A strength outside the range is the nearest inside it.
    Assert::IsTrue(Game::GarrisonOf(0).riflemen == Game::GarrisonOf(1).riflemen);
    Assert::IsTrue(Game::GarrisonOf(9).runners == Game::GarrisonOf(5).runners);
  }

  TEST_METHOD(ANestHasRunnersOnlyInPacksThatStandInTheOpenAndComeOneByOne)
  {
    std::uint32_t before = 0;
    for (std::uint8_t strength = 1; strength <= 5; ++strength)
    {
      const Game::GarrisonDesc garrison = Game::NestGarrisonOf(strength);
      Assert::IsTrue(garrison.riflemen == 0 && garrison.runners > before);
      before = garrison.runners;
    }

    // Until a board comes up that has more than one pack.
    Game::OrderTuning tuning;
    for (tuning.seed = 1; tuning.seed < 50; ++tuning.seed)
    {
      const Outing look(tuning, NestLand());
      if (look.director.Board().offers[0].strength == 3)
      {
        break;
      }
    }
    Outing outing(tuning, NestLand());
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    Assert::IsTrue(offer.strength == 3);
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    Assert::IsTrue(garrison.size() == Game::NestGarrisonOf(3).runners);
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    for (const Game::SoldierId id : garrison)
    {
      const Game::Soldier* body = outing.simulation.Find(id);
      Assert::IsTrue(body->kind == Game::BodyKind::Runner);
      Assert::IsTrue(std::hypot(body->motion.feet.x - site.xMeters, body->motion.feet.z - site.zMeters) < Game::SITE_PAD_RADIUS_METERS);
      // Nobody is posted inside something.
      const XMVECTOR feet = XMLoadFloat3(&body->motion.feet);
      Assert::IsTrue(XMVector3NearEqual(feet, outing.simulation.World().KeepClear(feet), XMVectorReplicate(1.0e-3f)));
      // Nor on somebody.
      for (const Game::SoldierId other : garrison)
      {
        const Game::Soldier* beside = outing.simulation.Find(other);
        Assert::IsTrue(other == id || std::hypot(beside->motion.feet.x - body->motion.feet.x, beside->motion.feet.z - body->motion.feet.z) >
                                        Game::CHARACTER_RADIUS_METERS);
      }
    }

    // From outside, 25 meters off the first of them and away from the others, only its own pack wakes.
    const Game::Soldier* first = outing.simulation.Find(garrison.front());
    const float outX = first->motion.feet.x - site.xMeters;
    const float outZ = first->motion.feet.z - site.zMeters;
    const float out = 25.0f / std::hypot(outX, outZ);
    outing.simulation.Place(outing.player, first->motion.feet.x + outX * out, first->motion.feet.z + outZ * out);
    outing.Run(1);
    const auto awake = std::ranges::count_if(garrison, [&outing](Game::SoldierId _id) { return outing.director.IsAwake(_id); });
    Assert::IsTrue(outing.director.IsAwake(garrison.front()));
    Assert::IsTrue(awake == 3);

    // Felled like any garrison, they leave an order to bring home.
    outing.FellGarrison();
    outing.Run(2);
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::Homeward);
  }

  TEST_METHOD(TheBoardOpensWithThreeOffersAndNobodyComesForThePlayer)
  {
    Outing outing;
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.offerCount == Game::BOARD_OFFERS);
    Assert::IsTrue(board.stage == Game::OrderStage::None);
    Assert::IsTrue(board.offers[0].site != board.offers[1].site && board.offers[1].site != board.offers[2].site &&
                   board.offers[0].site != board.offers[2].site);

    // The hub is safe: without an order there is nobody in the world but the player.
    outing.Run(600);
    Assert::IsTrue(outing.simulation.Soldiers().size() == 1);
    Assert::IsTrue(outing.director.Standing() == 0);
  }

  TEST_METHOD(AnOrderIsGivenAtTheTerminalAndNowhereElse)
  {
    Outing outing;
    const std::uint32_t revision = outing.director.Revision();
    const Game::OrderOffer offer = outing.director.Board().offers[1];

    // From the middle of the hub the terminal is out of reach.
    Assert::IsFalse(outing.director.Take(1, offer, outing.simulation));
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::None);
    Assert::IsTrue(outing.director.Revision() == revision);

    outing.StandAtTerminal();
    // An offer that is not the one standing there, or a place the board does not have, is not given.
    Game::OrderOffer other = offer;
    other.strength = static_cast<std::uint8_t>(offer.strength % 5 + 1);
    Assert::IsFalse(outing.director.Take(1, other, outing.simulation));
    Assert::IsFalse(outing.director.Take(3, offer, outing.simulation));

    Assert::IsTrue(outing.director.Take(1, offer, outing.simulation));
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::Out);
    Assert::IsTrue(board.active == offer);
    Assert::IsTrue(outing.director.Revision() != revision);
    // The board is full again, and what it now offers is somewhere else.
    Assert::IsTrue(board.offerCount == Game::BOARD_OFFERS);
    for (std::size_t index = 0; index < board.offerCount; ++index)
    {
      Assert::IsTrue(board.offers[index].site != offer.site);
    }

    // One order at a time.
    Assert::IsFalse(outing.director.Take(0, board.offers[0], outing.simulation));
  }

  TEST_METHOD(TheGarrisonStandsAtTheSiteOfTheOrder)
  {
    Outing outing;
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    const Game::GarrisonDesc expected = Game::GarrisonOf(offer.strength);
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    Assert::IsTrue(garrison.size() == expected.riflemen + expected.runners);
    Assert::IsTrue(outing.director.Standing() == garrison.size());

    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    std::size_t runners = 0;
    for (const Game::SoldierId id : garrison)
    {
      const Game::Soldier* body = outing.simulation.Find(id);
      Assert::IsNotNull(body);
      Assert::IsTrue(Game::IsAlive(body->vitals));
      Assert::IsFalse(outing.director.IsAwake(id));
      runners += body->kind == Game::BodyKind::Runner ? 1U : 0U;
      // On the pad, and not in the middle of it where the buildings are.
      const float fromMiddle = std::hypot(body->motion.feet.x - site.xMeters, body->motion.feet.z - site.zMeters);
      Assert::IsTrue(fromMiddle < Game::SITE_PAD_RADIUS_METERS + 2.0f);
    }
    Assert::IsTrue(runners == expected.runners);
  }

  TEST_METHOD(TheGarrisonStandsStillUntilThePlayerComes)
  {
    Outing outing;
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    std::vector<XMFLOAT3> posts;
    posts.reserve(garrison.size());
    for (const Game::SoldierId id : garrison)
    {
      posts.push_back(outing.simulation.Find(id)->motion.feet);
    }

    // Ten seconds with the player at the hub: nobody has moved, and nobody has fired.
    outing.Run(300);
    for (std::size_t index = 0; index < garrison.size(); ++index)
    {
      const Game::Soldier* body = outing.simulation.Find(garrison[index]);
      Assert::IsFalse(outing.director.IsAwake(garrison[index]));
      Assert::AreEqual(posts[index].x, body->motion.feet.x, 1.0e-3f);
      Assert::AreEqual(posts[index].z, body->motion.feet.z, 1.0e-3f);
    }
    Assert::IsTrue(outing.simulation.Bolts().empty());

    // The player walks up to the first of them, and its group is awake the tick after.
    const Game::Soldier* first = outing.simulation.Find(garrison.front());
    outing.simulation.Place(outing.player, first->motion.feet.x + 10.0f, first->motion.feet.z);
    outing.Run(1);
    Assert::IsTrue(outing.director.IsAwake(garrison.front()));
    // And it fights: within three seconds somebody at the site has moved or fired.
    bool fought = false;
    for (int tick = 0; tick < 90 && !fought; ++tick)
    {
      outing.Run(1);
      fought = !outing.simulation.Bolts().empty() || std::fabs(first->motion.feet.x - posts.front().x) > 0.5f ||
               std::fabs(first->motion.feet.z - posts.front().z) > 0.5f;
      first = outing.simulation.Find(garrison.front());
    }
    Assert::IsTrue(fought);
    (void)offer;
  }

  TEST_METHOD(AGroupWakesWhenThePlayerIsNearItAndTheOthersSleepOn)
  {
    // A strength with more than one group of riflemen: look for it on the board.
    Outing outing;
    std::size_t index = 0;
    for (std::size_t offer = 0; offer < Game::BOARD_OFFERS; ++offer)
    {
      if (outing.director.Board().offers[offer].strength > outing.director.Board().offers[index].strength)
      {
        index = offer;
      }
    }
    const Game::OrderOffer offer = outing.TakeAtTerminal(index);
    const Game::GarrisonDesc desc = Game::GarrisonOf(offer.strength);
    Assert::IsTrue(desc.riflemen >= 3);
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);

    // The player stands beyond the first rifleman, on the line from the middle of the pad through it.
    const Game::Soldier* first = outing.simulation.Find(garrison.front());
    const float outX = first->motion.feet.x - site.xMeters;
    const float outZ = first->motion.feet.z - site.zMeters;
    const float out = std::hypot(outX, outZ);
    const float playerX = first->motion.feet.x + outX / out * 25.0f;
    const float playerZ = first->motion.feet.z + outZ / out * 25.0f;
    outing.simulation.Place(outing.player, playerX, playerZ);
    outing.Run(1);

    // A group of two is awake when either of it is within thirty meters, and not otherwise.
    const Game::OrderTuning tuning;
    const auto metersTo = [&](std::size_t _member)
    {
      const Game::Soldier* body = outing.simulation.Find(garrison[_member]);
      return std::hypot(body->motion.feet.x - playerX, body->motion.feet.z - playerZ);
    };
    Assert::IsTrue(outing.director.IsAwake(garrison[0]));
    for (std::size_t member = 0; member < desc.riflemen; ++member)
    {
      const std::size_t firstOfGroup = member / 2 * 2;
      const std::size_t lastOfGroup = std::min<std::size_t>(firstOfGroup + 1, desc.riflemen - 1);
      const bool isNear = metersTo(firstOfGroup) <= tuning.wakeMeters || metersTo(lastOfGroup) <= tuning.wakeMeters;
      Assert::IsTrue(outing.director.IsAwake(garrison[member]) == isNear);
    }
    // The pack waits for a player who is closer than that, whoever else fights.
    for (std::size_t member = desc.riflemen; member < garrison.size(); ++member)
    {
      Assert::IsTrue(outing.director.IsAwake(garrison[member]) == (metersTo(member) <= tuning.runnerWakeMeters));
    }
  }

  TEST_METHOD(AHitOnOneRiflemanWakesThemAllAndNotTheRunners)
  {
    Outing outing;
    std::size_t index = 0;
    for (std::size_t offer = 0; offer < Game::BOARD_OFFERS; ++offer)
    {
      if (outing.director.Board().offers[offer].strength > outing.director.Board().offers[index].strength)
      {
        index = offer;
      }
    }
    const Game::OrderOffer offer = outing.TakeAtTerminal(index);
    const Game::GarrisonDesc desc = Game::GarrisonOf(offer.strength);
    Assert::IsTrue(desc.riflemen >= 3 && desc.runners > 0);
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    const Game::Soldier* first = outing.simulation.Find(garrison.front());
    const XMVECTOR chest = XMVectorSet(first->motion.feet.x, first->motion.feet.y + 1.0f, first->motion.feet.z, 0.0f);

    // A place 45 meters from the first rifleman with a line to it: further than anyone sees.
    float fromX = 0.0f;
    float fromZ = 0.0f;
    bool hasLine = false;
    for (int turn = 0; turn < 24 && !hasLine; ++turn)
    {
      const float bearingRadians = static_cast<float>(turn) * XM_2PI / 24.0f;
      fromX = first->motion.feet.x + std::sin(bearingRadians) * 45.0f;
      fromZ = first->motion.feet.z + std::cos(bearingRadians) * 45.0f;
      const XMVECTOR eye = XMVectorSet(fromX, first->motion.feet.y + 1.4f, fromZ, 0.0f);
      const XMVECTOR line = XMVectorSubtract(chest, eye);
      const float meters = XMVectorGetX(XMVector3Length(line));
      hasLine = !outing.simulation.World().RayMeters(eye, XMVectorScale(line, 1.0f / meters), meters).has_value();
      for (const Game::SoldierId id : garrison)
      {
        const Game::Soldier* body = outing.simulation.Find(id);
        hasLine = hasLine && std::hypot(body->motion.feet.x - fromX, body->motion.feet.z - fromZ) > 31.0f;
      }
    }
    Assert::IsTrue(hasLine);
    outing.simulation.Place(outing.player, fromX, fromZ);
    outing.Run(30);
    for (const Game::SoldierId id : garrison)
    {
      Assert::IsFalse(outing.director.IsAwake(id));
    }

    // The player shoots it. A slug is there at once.
    Game::SoldierCommand shoot;
    shoot.weapon = Game::WeaponKind::Autorifle;
    shoot.move.yawRadians = std::atan2(first->motion.feet.x - fromX, first->motion.feet.z - fromZ);
    shoot.move.buttons = Game::Button::FIRE;
    outing.simulation.Command(outing.player, shoot);
    bool woke = false;
    for (int tick = 0; tick < 60 && !woke; ++tick)
    {
      outing.Run(1);
      woke = outing.director.IsAwake(garrison.front());
    }
    Assert::IsTrue(woke);
    // Every rifleman heard it, on whatever side of the site, and the pack waits on.
    for (std::size_t member = 0; member < garrison.size(); ++member)
    {
      Assert::IsTrue(outing.director.IsAwake(garrison[member]) == (member < desc.riflemen));
    }
  }

  TEST_METHOD(RiflemenArePostedBesideCoverAndRunnersWhereTheHubDoesNotSeeThem)
  {
    Outing outing;
    std::size_t index = 0;
    for (std::size_t offer = 0; offer < Game::BOARD_OFFERS; ++offer)
    {
      if (outing.director.Board().offers[offer].strength > outing.director.Board().offers[index].strength)
      {
        index = offer;
      }
    }
    const Game::OrderOffer offer = outing.TakeAtTerminal(index);
    const Game::GarrisonDesc desc = Game::GarrisonOf(offer.strength);
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    const Game::Arena& world = outing.simulation.World();
    const Game::Arena::HubDesc hub = world.Hub();

    // How far a point is from the nearest face of the nearest cover, on the level.
    const auto metersToCover = [&world](const XMFLOAT3& _feet)
    {
      float nearest = 1.0e9f;
      for (const Game::Box& box : world.Cover())
      {
        const float beyondX = std::max({box.min.x - _feet.x, _feet.x - box.max.x, 0.0f});
        const float beyondZ = std::max({box.min.z - _feet.z, _feet.z - box.max.z, 0.0f});
        nearest = std::min(nearest, std::hypot(beyondX, beyondZ));
      }
      return nearest;
    };
    for (std::size_t member = 0; member < desc.riflemen; ++member)
    {
      // A few steps from a piece of cover at most, and not in it: over 3,000 seeds it was 0.5 to 4.5 meters, the most
      // where the way out of the site runs at an angle past a long wall.
      const float meters = metersToCover(outing.simulation.Find(garrison[member])->motion.feet);
      Assert::IsTrue(meters > 0.2f && meters < 5.0f);
    }
    for (std::size_t member = desc.riflemen; member < garrison.size(); ++member)
    {
      // No line from the head of somebody in the middle of the hub to the middle of a runner.
      const Game::Soldier* runner = outing.simulation.Find(garrison[member]);
      const XMVECTOR eye = XMVectorSet(hub.xMeters, world.Ground().HeightMeters(hub.xMeters, hub.zMeters) + 1.7f, hub.zMeters, 0.0f);
      const XMVECTOR line =
        XMVectorSubtract(XMVectorSet(runner->motion.feet.x, runner->motion.feet.y + 0.5f, runner->motion.feet.z, 0.0f), eye);
      const float meters = XMVectorGetX(XMVector3Length(line));
      Assert::IsTrue(world.RayMeters(eye, XMVectorScale(line, 1.0f / meters), meters).has_value());
    }
  }

  TEST_METHOD(ARiflemanStaysAtItsCoverWhileThePlayerStandsOff)
  {
    Outing outing;
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    const Game::Soldier* first = outing.simulation.Find(garrison.front());
    const XMFLOAT3 post = first->motion.feet;
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    const float outX = post.x - site.xMeters;
    const float outZ = post.z - site.zMeters;
    const float out = std::hypot(outX, outZ);
    // The player comes within sight of it and then stands 50 meters out for twenty seconds. The first
    // garrisons walked out to their fighting distance of 25 meters; this one goes no further than
    // round its own piece of cover.
    outing.simulation.Place(outing.player, post.x + outX / out * 25.0f, post.z + outZ / out * 25.0f);
    outing.Run(1);
    outing.simulation.Place(outing.player, post.x + outX / out * 50.0f, post.z + outZ / out * 50.0f);
    float furthestMeters = 0.0f;
    for (int tick = 0; tick < 600; ++tick)
    {
      outing.Run(1);
      // The player is not there to be felled: the test is of where the rifleman goes.
      outing.simulation.Restore(outing.player);
      first = outing.simulation.Find(garrison.front());
      furthestMeters = std::max(furthestMeters, std::hypot(first->motion.feet.x - post.x, first->motion.feet.z - post.z));
    }
    Assert::IsTrue(outing.director.IsAwake(garrison.front()));
    Assert::IsTrue(furthestMeters < 12.0f);
  }

  TEST_METHOD(AClearedSiteSendsThePlayerHomeAndTheHubCompletesTheOrder)
  {
    Outing outing;
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    outing.simulation.Place(outing.player, site.xMeters + 60.0f, site.zMeters);
    outing.Run(1);
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::Out);

    const std::uint32_t revision = outing.director.Revision();
    outing.FellGarrison();
    outing.Run(1);
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::Homeward);
    Assert::IsTrue(outing.director.Board().active == offer);
    Assert::IsTrue(outing.director.Standing() == 0);
    Assert::IsTrue(outing.director.Revision() != revision);

    // Away from the hub it stays open, however long.
    outing.Run(300);
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::Homeward);
    Assert::IsTrue(outing.director.Board().completed == 0);

    // Walking into the hub completes it, and the board is open again.
    const Game::Arena::HubDesc hub = outing.simulation.World().Hub();
    outing.simulation.Place(outing.player, hub.xMeters + Game::HUB_RADIUS_METERS - 2.0f, hub.zMeters);
    outing.Run(1);
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::None);
    Assert::IsTrue(board.lastEnding == Game::OrderEnding::Completed);
    Assert::IsTrue(board.completed == 1 && board.failed == 0);

    // And the next order can be taken, with a garrison of its own made of the bodies there are.
    const std::size_t bodies = outing.simulation.Soldiers().size();
    const Game::OrderOffer next = outing.TakeAtTerminal();
    Assert::IsTrue(next.site != offer.site);
    Assert::IsTrue(outing.director.Standing() == outing.director.Garrison().size());
    const Game::GarrisonDesc was = Game::GarrisonOf(offer.strength);
    const Game::GarrisonDesc is = Game::GarrisonOf(next.strength);
    const std::size_t added =
      (is.riflemen > was.riflemen ? is.riflemen - was.riflemen : 0U) + (is.runners > was.runners ? is.runners - was.runners : 0U);
    Assert::IsTrue(outing.simulation.Soldiers().size() == bodies + added);
    for (const Game::SoldierId id : outing.director.Garrison())
    {
      const Game::Soldier* body = outing.simulation.Find(id);
      const Game::Arena::SiteDesc& nextSite = outing.SiteOf(next);
      Assert::IsTrue(Game::IsAlive(body->vitals));
      Assert::IsTrue(std::hypot(body->motion.feet.x - nextSite.xMeters, body->motion.feet.z - nextSite.zMeters) <
                     Game::SITE_PAD_RADIUS_METERS + 2.0f);
    }
  }

  TEST_METHOD(ComingHomeMendsThePlayer)
  {
    Outing outing;
    (void)outing.TakeAtTerminal();
    outing.FellGarrison();
    outing.Run(1);
    // Hurt on the way: the plating is half gone.
    outing.simulation.Restore(outing.player, 0.5f);
    const float hurt = outing.simulation.Find(outing.player)->vitals.platingPoints;
    outing.Run(1);
    // The terminal is in the hub, so the player is home at once.
    Assert::IsTrue(outing.director.Board().lastEnding == Game::OrderEnding::Completed);
    Assert::IsTrue(outing.simulation.Find(outing.player)->vitals.platingPoints > hurt);
  }

  TEST_METHOD(ComingHomeDoesNotStopAPlayerWhoWalksIn)
  {
    // The player's client predicts each step from the speed it had. A server that stopped the player to
    // pay would be seen to: the player jolts back as the next snapshot puts the prediction right.
    Outing outing;
    (void)outing.TakeAtTerminal();
    outing.FellGarrison();
    outing.Run(1);
    const Game::Arena::HubDesc hub = outing.simulation.World().Hub();
    outing.simulation.Place(outing.player, hub.xMeters + Game::HUB_RADIUS_METERS + 6.0f, hub.zMeters);
    Game::SoldierCommand walkIn;
    walkIn.move.forward = 1.0f;
    walkIn.move.yawRadians = -XM_PIDIV2; // toward -X, where the hub is
    outing.simulation.Command(outing.player, walkIn);

    float speedBefore = 0.0f;
    for (int tick = 0; tick < 90 && outing.director.Board().completed == 0; ++tick)
    {
      speedBefore = std::fabs(outing.simulation.Find(outing.player)->motion.velocity.x);
      outing.Run(1);
    }
    Assert::IsTrue(outing.director.Board().lastEnding == Game::OrderEnding::Completed);
    Assert::IsTrue(speedBefore > 0.9f * Game::LIGHT_RUN_METERS_PER_SECOND);
    // The step in which it was paid was walked at the speed of the one before.
    Assert::IsTrue(std::fabs(outing.simulation.Find(outing.player)->motion.velocity.x) >= speedBefore - 0.01f);
  }

  TEST_METHOD(DyingFailsTheOrderAndThePlayerReappearsAtTheHub)
  {
    Outing outing;
    (void)outing.TakeAtTerminal();
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    const Game::Soldier* first = outing.simulation.Find(garrison.front());
    outing.simulation.Place(outing.player, first->motion.feet.x + 15.0f, first->motion.feet.z);
    outing.Run(30);
    Assert::IsTrue(outing.director.IsAwake(garrison.front()));

    outing.simulation.Restore(outing.player, 0.0f);
    outing.Run(1);
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::None);
    Assert::IsTrue(board.lastEnding == Game::OrderEnding::Failed);
    Assert::IsTrue(board.failed == 1 && board.completed == 0);
    Assert::IsTrue(outing.director.PlayerDeaths() == 1);
    Assert::IsTrue(outing.director.Garrison().empty());
    // Nobody of the garrison is left to follow the player home.
    for (const Game::SoldierId id : garrison)
    {
      Assert::IsFalse(Game::IsAlive(outing.simulation.Find(id)->vitals));
    }

    // Down for three seconds, then whole and at the hub.
    Assert::IsTrue(outing.MetersFromHub() > 100.0f);
    outing.Run(100);
    Assert::IsTrue(Game::IsAlive(outing.simulation.Find(outing.player)->vitals));
    Assert::IsTrue(outing.MetersFromHub() < 1.0f);
    Assert::IsTrue(outing.director.PlayerDeaths() == 1);
    Assert::IsTrue(outing.simulation.Bolts().empty());
  }

  TEST_METHOD(DyingOnTheWayHomeFailsTheOrderToo)
  {
    Outing outing;
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    outing.simulation.Place(outing.player, site.xMeters + 60.0f, site.zMeters);
    outing.FellGarrison();
    outing.Run(1);
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::Homeward);
    outing.simulation.Restore(outing.player, 0.0f);
    outing.Run(1);
    Assert::IsTrue(outing.director.Board().lastEnding == Game::OrderEnding::Failed);
    Assert::IsTrue(outing.director.Board().completed == 0);
  }

  TEST_METHOD(AnOrderThatIsLeftAloneFailsAtItsLimit)
  {
    Game::OrderTuning tuning;
    tuning.limitTicks = 200;
    Outing outing(tuning);
    (void)outing.TakeAtTerminal();
    outing.Run(200);
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::Out);
    outing.Run(1);
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::None);
    Assert::IsTrue(outing.director.Board().lastEnding == Game::OrderEnding::Failed);
    Assert::IsTrue(outing.director.Board().failed == 1);
  }

  TEST_METHOD(ADeadPlayerIsGivenNoOrder)
  {
    Outing outing;
    outing.StandAtTerminal();
    outing.simulation.Restore(outing.player, 0.0f);
    Assert::IsFalse(outing.director.Take(0, outing.director.Board().offers[0], outing.simulation));
  }

  TEST_METHOD(AnOrderPaysItsRewardWhenItIsBroughtHomeAndNotBefore)
  {
    Outing outing;
    outing.director.SetMoney(250);
    Assert::IsTrue(outing.director.Board().money == 250);
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    Assert::IsTrue(offer.reward == offer.strength * Game::REWARD_PER_STRENGTH);
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    outing.simulation.Place(outing.player, site.xMeters + 60.0f, site.zMeters);
    outing.FellGarrison();
    outing.Run(2);
    // The site is cleared, and that alone pays nothing: the order pays at the hub.
    Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::Homeward);
    Assert::IsTrue(outing.director.Money() == 250);

    const Game::Arena::HubDesc hub = outing.simulation.World().Hub();
    outing.simulation.Place(outing.player, hub.xMeters, hub.zMeters);
    const std::uint32_t revision = outing.director.Revision();
    outing.Run(1);
    Assert::IsTrue(outing.director.Money() == 250U + offer.reward);
    Assert::IsTrue(outing.director.Board().lastPay == offer.reward);
    Assert::IsTrue(outing.director.Revision() != revision);
    // Standing in the hub afterwards pays nothing more.
    outing.Run(60);
    Assert::IsTrue(outing.director.Money() == 250U + offer.reward);
  }

  TEST_METHOD(AnOrderThatFailsPaysNothingAndTakesNothing)
  {
    Outing outing;
    outing.director.SetMoney(700);
    (void)outing.TakeAtTerminal();
    outing.simulation.Restore(outing.player, 0.0f);
    outing.Run(1);
    Assert::IsTrue(outing.director.Board().lastEnding == Game::OrderEnding::Failed);
    Assert::IsTrue(outing.director.Money() == 700);
    Assert::IsTrue(outing.director.Board().lastPay == 0);
  }

  TEST_METHOD(MoneyStopsAtTheMostThereCanBe)
  {
    Outing outing;
    outing.director.SetMoney(0xFFFFFFFFU - 50U);
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    outing.FellGarrison();
    outing.Run(2);
    const Game::Arena::HubDesc hub = outing.simulation.World().Hub();
    outing.simulation.Place(outing.player, hub.xMeters, hub.zMeters);
    outing.Run(1);
    Assert::IsTrue(offer.reward > 50);
    Assert::IsTrue(outing.director.Money() == 0xFFFFFFFFU);
  }

  TEST_METHOD(WaysThatAreGivenAreUsedByTheRiflemen)
  {
    Outing outing;
    outing.director.GiveWays(Game::WayField(outing.simulation.World()));
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    // In among the garrison everybody wakes, and the fight goes on as it does with ways made on the spot.
    outing.simulation.Place(outing.player, site.xMeters, site.zMeters);
    outing.Run(90);
    for (const Game::SoldierId id : outing.director.Garrison())
    {
      Assert::IsTrue(outing.director.IsAwake(id));
    }
  }

  TEST_METHOD(AModuleIsSoldAtTheTerminalForItsPriceAndFittedAtOnce)
  {
    Outing outing;
    outing.director.SetMoney(Game::OVERCHARGE_PRICE + 50);
    outing.StandAtTerminal();
    const std::uint32_t before = outing.director.Revision();
    Assert::IsTrue(outing.director.Buy(Game::ModuleKind::Overcharge, outing.simulation));
    Assert::IsTrue(outing.director.Money() == 50);
    Assert::IsTrue(outing.director.Board().modules == Game::ModuleBit(Game::ModuleKind::Overcharge));
    Assert::IsTrue(outing.simulation.Find(outing.player)->motion.modules == Game::ModuleBit(Game::ModuleKind::Overcharge));
    Assert::IsTrue(outing.director.Revision() != before);
  }

  TEST_METHOD(AModuleIsNotSoldTwiceOrOnCreditOrAwayFromTheTerminalOrToTheDead)
  {
    Outing outing;
    outing.director.SetMoney(Game::JUMP_JET_PRICE - 1);
    outing.StandAtTerminal();
    Assert::IsFalse(outing.director.Buy(Game::ModuleKind::JumpJet, outing.simulation));

    outing.director.SetMoney(5000);
    const Game::Arena::StartDesc start = outing.simulation.World().Start();
    outing.simulation.Place(outing.player, start.xMeters, start.zMeters);
    Assert::IsFalse(outing.director.Buy(Game::ModuleKind::JumpJet, outing.simulation));

    outing.StandAtTerminal();
    outing.simulation.Restore(outing.player, 0.0f);
    Assert::IsFalse(outing.director.Buy(Game::ModuleKind::JumpJet, outing.simulation));
    outing.simulation.Restore(outing.player);
    Assert::IsTrue(outing.director.Buy(Game::ModuleKind::JumpJet, outing.simulation));
    Assert::IsFalse(outing.director.Buy(Game::ModuleKind::JumpJet, outing.simulation));
    Assert::IsTrue(outing.director.Money() == 5000 - Game::JUMP_JET_PRICE);
    Assert::IsTrue(outing.director.Board().modules == Game::ModuleBit(Game::ModuleKind::JumpJet));
  }

  TEST_METHOD(AModuleCanBeBoughtWhileAnOrderIsOutAndSurvivesDying)
  {
    Outing outing;
    outing.director.SetMoney(Game::OVERCHARGE_PRICE + Game::JUMP_JET_PRICE);
    (void)outing.TakeAtTerminal();
    Assert::IsTrue(outing.director.Buy(Game::ModuleKind::Overcharge, outing.simulation));
    Assert::IsTrue(outing.director.Buy(Game::ModuleKind::JumpJet, outing.simulation));
    Assert::IsTrue(outing.director.Money() == 0);

    // Killed and put back at the hub: the order fails, the modules stay.
    outing.simulation.Restore(outing.player, 0.0f);
    outing.Run(600);
    Assert::IsTrue(Game::IsAlive(outing.simulation.Find(outing.player)->vitals));
    Assert::IsTrue(outing.director.Board().modules == Game::EVERY_MODULE);
    Assert::IsTrue(outing.simulation.Find(outing.player)->motion.modules == Game::EVERY_MODULE);
  }

  TEST_METHOD(AGarrisonCrowdsThePlayerWithoutStandingInEachOther)
  {
    // Wild shots and the longest rest between blows, so that the player stands there long enough to be crowded.
    Game::OrderTuning tuning;
    tuning.runner = Game::RunnerTuningFor(4);
    tuning.runner.restTicks = 255;
    tuning.soldier.aimErrorRadians = 1.5f;
    Outing outing(tuning);
    (void)outing.TakeAtTerminal(outing.Strongest());
    const std::vector<Game::SoldierId> garrison = outing.director.Garrison();
    std::vector<Game::SoldierId> pack;
    for (const Game::SoldierId id : garrison)
    {
      if (outing.simulation.Find(id)->kind == Game::BodyKind::Runner)
      {
        pack.push_back(id);
      }
    }
    Assert::IsTrue(pack.size() >= 3);
    const auto apartMeters = [&outing](Game::SoldierId _one, Game::SoldierId _other)
    {
      const XMFLOAT3 one = outing.simulation.Find(_one)->motion.feet;
      const XMFLOAT3 other = outing.simulation.Find(_other)->motion.feet;
      return std::hypot(one.x - other.x, one.z - other.z);
    };

    const XMFLOAT3 waits = outing.simulation.Find(pack.front())->motion.feet;
    outing.simulation.Place(outing.player, waits.x + 6.0f, waits.z);
    float nearestPairMeters = 1.0e9f;
    float furthestFromPlayerMeters = 0.0f;
    for (int tick = 0; tick < 540; ++tick)
    {
      outing.simulation.Restore(outing.player);
      outing.Run(1);
      if (tick < 240)
      {
        continue;
      }
      for (std::size_t first = 0; first < pack.size(); ++first)
      {
        furthestFromPlayerMeters = std::max(furthestFromPlayerMeters, apartMeters(pack[first], outing.player));
        // Nobody stands in the player either.
        Assert::IsTrue(apartMeters(pack[first], outing.player) > Game::CHARACTER_RADIUS_METERS + Game::RUNNER_HALF_WIDTH_METERS - 0.05f);
        for (std::size_t second = first + 1; second < pack.size(); ++second)
        {
          nearestPairMeters = std::min(nearestPairMeters, apartMeters(pack[first], pack[second]));
        }
      }
    }
    // Each runner is 1.2 meters wide. Pressed together they give a little, and no more than a hand's width.
    Assert::IsTrue(nearestPairMeters > 2.0f * Game::RUNNER_HALF_WIDTH_METERS - 0.1f);
    // And all of them are within reach of a blow, around the player and not in a queue behind one another.
    Assert::IsTrue(furthestFromPlayerMeters < tuning.runner.strikeFromMeters);
  }

  TEST_METHOD(TheGarrisonHoldsItsFireWhileThePlayerIsDown)
  {
    Game::OrderTuning tuning;
    tuning.soldier = Game::SoldierTuningFor(5);
    tuning.playerRespawnTicks = 300;
    Outing outing(tuning);
    (void)outing.TakeAtTerminal(outing.Strongest());
    const XMFLOAT3 post = outing.simulation.Find(outing.director.Garrison().front())->motion.feet;
    outing.simulation.Place(outing.player, post.x + 10.0f, post.z);
    for (int tick = 0; tick < 1800 && Game::IsAlive(outing.simulation.Find(outing.player)->vitals); ++tick)
    {
      outing.Run(1);
    }
    Assert::IsFalse(Game::IsAlive(outing.simulation.Find(outing.player)->vitals));
    // Bolts already in the air land in the first moments; after that nothing is fired until the player is back.
    outing.Run(10);
    for (int tick = 0; tick < 200; ++tick)
    {
      outing.Run(1);
      Assert::IsTrue(outing.simulation.Events().empty());
    }
  }

  TEST_METHOD(TheSameSeedGivesTheSameOuting)
  {
    // A minute under fire at a site, twice.
    const auto play = []
    {
      auto outing = std::make_unique<Outing>();
      (void)outing->TakeAtTerminal(outing->Strongest());
      const XMFLOAT3 post = outing->simulation.Find(outing->director.Garrison().front())->motion.feet;
      outing->simulation.Place(outing->player, post.x + 10.0f, post.z);
      for (int tick = 0; tick < 1800; ++tick)
      {
        outing->simulation.Restore(outing->player);
        outing->Run(1);
      }
      return outing;
    };
    const std::unique_ptr<Outing> first = play();
    const std::unique_ptr<Outing> second = play();
    Assert::AreEqual(static_cast<int>(first->simulation.Soldiers().size()), static_cast<int>(second->simulation.Soldiers().size()));
    for (std::size_t index = 0; index < first->simulation.Soldiers().size(); ++index)
    {
      const Game::Soldier& one = first->simulation.Soldiers()[index];
      const Game::Soldier& other = second->simulation.Soldiers()[index];
      Assert::IsTrue(one.motion.feet.x == other.motion.feet.x && one.motion.feet.z == other.motion.feet.z);
      Assert::IsTrue(one.vitals.platingPoints == other.vitals.platingPoints);
    }
  }

  TEST_METHOD(RiflemenStandWithTheStrengthOfTheirTuning)
  {
    // The soldiers are built weaker than the player (ADR-014), and the player is not.
    Game::OrderTuning tuning;
    tuning.soldier.strength = 0.5f;
    Outing outing(tuning);
    // Other numbers count from the next garrison on.
    for (const float strength : {0.5f, 1.0f})
    {
      Game::SoldierAiTuning soldier = tuning.soldier;
      soldier.strength = strength;
      outing.director.SetSoldierTuning(soldier);
      (void)outing.TakeAtTerminal();
      const Game::Soldier* rifleman = outing.simulation.Find(outing.director.Garrison().front());
      Assert::IsTrue(rifleman->kind == Game::BodyKind::Soldier);
      Assert::AreEqual(Game::LIGHT_SHIELD_POINTS * strength, rifleman->vitals.shieldPoints, 1.0e-4f);
      Assert::AreEqual(Game::LIGHT_PLATING_POINTS * strength, rifleman->vitals.platingPoints, 1.0e-4f);
      Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, outing.simulation.Find(outing.player)->vitals.shieldPoints, 1.0e-4f);
      outing.FellGarrison();
      outing.Run(2); // the player stands in the hub, so the order is home at once
      Assert::IsTrue(outing.director.Board().stage == Game::OrderStage::None);
    }
  }

  TEST_METHOD(AClearedSiteOffersOneMoreOrderAtTheNearestOtherSiteAndAPointStronger)
  {
    Outing outing;
    const Game::OrderOffer offer = outing.TakeAtTerminal();
    Assert::IsFalse(outing.director.Board().hasFurther);
    const Game::Arena::SiteDesc& site = outing.SiteOf(offer);
    outing.simulation.Place(outing.player, site.xMeters + 60.0f, site.zMeters);
    outing.FellGarrison();
    outing.Run(2);

    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::Homeward && board.hasFurther);
    Assert::IsTrue(board.pressOffers == 1 && board.pressesTaken == 0);
    Assert::IsTrue(board.further.site != offer.site);
    Assert::IsTrue(board.further.strength == std::min<int>(offer.strength + 1, Game::STRONGEST_ORDER_STRENGTH));
    Assert::IsTrue(board.further.reward == board.further.strength * Game::PRESS_ON_REWARD_PER_STRENGTH);
    // No other site is nearer to the one that was cleared.
    const std::vector<Game::Arena::SiteDesc>& sites = outing.simulation.World().Sites();
    const Game::Arena::SiteDesc& next = sites[board.further.site];
    const float nextMeters = std::hypot(next.xMeters - site.xMeters, next.zMeters - site.zMeters);
    for (std::size_t index = 0; index < sites.size(); ++index)
    {
      Assert::IsTrue(index == offer.site ||
                     std::hypot(sites[index].xMeters - site.xMeters, sites[index].zMeters - site.zMeters) >= nextMeters);
    }
  }

  TEST_METHOD(PressingOnStandsTheNextGarrisonAndBothOrdersArePaidAtTheHub)
  {
    Outing outing;
    outing.director.SetMoney(40);
    const Game::OrderOffer first = outing.TakeAtTerminal();
    const Game::Arena::SiteDesc& site = outing.SiteOf(first);
    outing.simulation.Place(outing.player, site.xMeters + 60.0f, site.zMeters);
    outing.FellGarrison();
    outing.Run(2);
    const Game::OrderOffer further = outing.director.Board().further;

    // An order that is not the one offered is not given.
    Game::OrderOffer other = further;
    other.reward = 9999;
    Assert::IsFalse(outing.director.PressOn(other, outing.simulation));
    Assert::IsTrue(outing.director.PressOn(further, outing.simulation));
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::Out && board.active == further);
    Assert::IsTrue(board.carried == first.reward && !board.hasFurther && board.pressesTaken == 1);
    Assert::IsTrue(outing.director.Money() == 40);
    const Game::GarrisonDesc garrison = Game::GarrisonOf(further.strength);
    Assert::IsTrue(outing.director.Garrison().size() == garrison.riflemen + garrison.runners);
    // It stands at the further site, alive.
    const Game::Arena::SiteDesc& next = outing.SiteOf(further);
    for (const Game::SoldierId id : outing.director.Garrison())
    {
      const Game::Soldier* body = outing.simulation.Find(id);
      Assert::IsTrue(Game::IsAlive(body->vitals));
      Assert::IsTrue(std::hypot(body->motion.feet.x - next.xMeters, body->motion.feet.z - next.zMeters) < 40.0f);
    }
    // Asked twice, it is given once.
    Assert::IsFalse(outing.director.PressOn(further, outing.simulation));

    // The second site cleared: home, and no third order.
    outing.simulation.Place(outing.player, next.xMeters + 60.0f, next.zMeters);
    outing.FellGarrison();
    outing.Run(2);
    Assert::IsTrue(board.stage == Game::OrderStage::Homeward && !board.hasFurther);
    Assert::IsTrue(board.pressOffers == 1);
    Assert::IsTrue(outing.director.Money() == 40);

    const Game::Arena::HubDesc hub = outing.simulation.World().Hub();
    outing.simulation.Place(outing.player, hub.xMeters, hub.zMeters);
    outing.Run(1);
    Assert::IsTrue(outing.director.Money() == 40U + first.reward + further.reward);
    Assert::IsTrue(board.lastPay == first.reward + further.reward);
    Assert::IsTrue(board.completed == 2 && board.failed == 0 && board.carried == 0);
    Assert::IsTrue(board.stage == Game::OrderStage::None);
  }

  TEST_METHOD(DyingAfterPressingOnLosesThePayOfBothOrders)
  {
    Outing outing;
    outing.director.SetMoney(40);
    const Game::OrderOffer first = outing.TakeAtTerminal();
    const Game::Arena::SiteDesc& site = outing.SiteOf(first);
    outing.simulation.Place(outing.player, site.xMeters + 60.0f, site.zMeters);
    outing.FellGarrison();
    outing.Run(2);
    Assert::IsTrue(outing.director.PressOn(outing.director.Board().further, outing.simulation));

    outing.simulation.Restore(outing.player, 0.0f);
    outing.Run(2);
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Failed);
    Assert::IsTrue(outing.director.Money() == 40 && board.lastPay == 0);
    Assert::IsTrue(board.completed == 0 && board.failed == 2 && board.carried == 0 && !board.hasFurther);
    Assert::IsTrue(outing.director.Garrison().empty());
  }

  TEST_METHOD(GoingHomeWithoutPressingOnPaysTheOneOrderAndTheOfferIsGone)
  {
    Outing outing;
    const Game::OrderOffer first = outing.TakeAtTerminal();
    // Before the site is cleared there is nothing to press on with.
    Assert::IsFalse(outing.director.PressOn(outing.director.Board().further, outing.simulation));
    const Game::Arena::SiteDesc& site = outing.SiteOf(first);
    outing.simulation.Place(outing.player, site.xMeters + 60.0f, site.zMeters);
    outing.FellGarrison();
    outing.Run(2);
    const Game::OrderOffer further = outing.director.Board().further;

    const Game::Arena::HubDesc hub = outing.simulation.World().Hub();
    outing.simulation.Place(outing.player, hub.xMeters, hub.zMeters);
    outing.Run(1);
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(outing.director.Money() == first.reward && board.completed == 1);
    Assert::IsTrue(!board.hasFurther && board.pressOffers == 1 && board.pressesTaken == 0);
    Assert::IsFalse(outing.director.PressOn(further, outing.simulation));
  }

  TEST_METHOD(TheGateSpendsATripAndTheIslandsGateLeadsBackForNothing)
  {
    Outing outing({}, PrinterLand());
    Assert::IsTrue(outing.director.GateTrips() == Game::FIRST_GATE_TRIPS);
    outing.GoToPrinter();
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.gateTrips == 0);
    Assert::IsTrue(board.active.strength >= 3 && board.active.reward == board.active.strength * Game::REWARD_PER_STRENGTH);
    // The player stands before the gate, on the side of the printer, and does not go straight back.
    const Game::Arena::GateDesc gate = *outing.Printer().gate;
    const XMFLOAT3 feet = outing.simulation.Find(outing.player)->motion.feet;
    Assert::AreEqual(gate.xMeters, feet.x, 0.5f);
    Assert::IsTrue(feet.z > gate.zMeters + 2.0f * Game::GATE_REACH_METERS);
    outing.Run(10);
    Assert::IsTrue(board.stage == Game::OrderStage::Out);

    // Back before the printer is stopped: the order has failed, and the player is at the hub and not in its gate.
    outing.StandAtGate(gate);
    outing.Run(1);
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Failed && board.failed == 1);
    Assert::IsTrue(outing.MetersFromHub() < Game::HUB_RADIUS_METERS);
    Assert::IsTrue(outing.Standing() == 0);

    // With no trip left the gate is a gate and nothing more.
    outing.StandAtGate(*outing.simulation.World().Hub().gate);
    outing.Run(5);
    Assert::IsTrue(board.stage == Game::OrderStage::None);
    Assert::IsTrue(outing.MetersFromHub() < Game::HUB_RADIUS_METERS);
  }

  TEST_METHOD(ThePrinterNeverStopsUntilEveryLineIsCut)
  {
    Game::OrderTuning tuning;
    tuning.printTicks = 10;
    tuning.mostPrinted = 3;
    tuning.cutTicks = 40;
    Outing outing(tuning, PrinterLand());
    outing.GoToPrinter();
    const Game::OrderBoard& board = outing.director.Board();
    const Game::Arena::SiteDesc printer = outing.Printer();

    // It prints up to as many as it may, and again for each that falls.
    outing.Run(120);
    Assert::IsTrue(outing.Standing() == 3);
    for (int wave = 0; wave < 5; ++wave)
    {
      outing.simulation.Restore(outing.player);
      outing.FellGarrison();
      outing.Run(1);
      Assert::IsTrue(outing.Standing() <= 1);
      outing.simulation.Restore(outing.player);
      outing.Run(60);
      Assert::IsTrue(outing.Standing() == 3);
      Assert::IsTrue(board.stage == Game::OrderStage::Out, L"No number of runners that are felled stops it.");
    }
    // Those that fell are printed anew, so that it does not fill the land with bodies: three that stand, and those that still lie.
    outing.Run(200);
    Assert::IsTrue(outing.director.Garrison().size() < 24);

    // A cut that is stepped away from is begun anew.
    outing.Cut(printer.feeds[0], 30);
    Assert::IsTrue(board.workQuarters > 0 && board.feedsDone == 0);
    outing.simulation.Place(outing.player, 300.0f, 260.0f);
    outing.Run(1);
    Assert::IsTrue(board.workQuarters == 0);
    outing.Cut(printer.feeds[0], 39);
    Assert::IsTrue(board.feedsDone == 0);
    outing.Cut(printer.feeds[0], 1);
    Assert::IsTrue(board.feedsDone == 1);
    // The same line is not cut twice.
    outing.Cut(printer.feeds[0], 50);
    Assert::IsTrue(board.feedsDone == 1 && board.workQuarters == 0);

    outing.Cut(printer.feeds[2], 40);
    Assert::IsTrue(board.feedsDone == 5 && board.stage == Game::OrderStage::Out);
    outing.Cut(printer.feeds[1], 40);
    Assert::IsTrue(board.feedsDone == 7 && board.stage == Game::OrderStage::Homeward);
    Assert::IsFalse(board.hasFurther);

    // It prints nobody any more.
    outing.simulation.Restore(outing.player);
    outing.FellGarrison();
    outing.Run(60);
    Assert::IsTrue(outing.Standing() == 0);

    const std::uint16_t reward = board.active.reward;
    outing.StandAtGate(*printer.gate);
    outing.Run(1);
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Completed);
    Assert::IsTrue(board.money == reward && board.completed == 1);
    Assert::IsTrue(board.gateTrips == 0, L"The island does not pay for the next trip to it.");
  }

  TEST_METHOD(EachLineThatIsCutSlowsThePrinter)
  {
    // How long it takes to have six more runners, with none and with two lines cut.
    const auto ticksForSix = [](std::size_t _cuts)
    {
      Game::OrderTuning tuning;
      tuning.printTicks = 30;
      tuning.mostPrinted = 200;
      tuning.cutTicks = 1;
      Outing outing(tuning, PrinterLand());
      outing.GoToPrinter();
      const std::vector<Game::Arena::FeedDesc> feeds = outing.Printer().feeds;
      for (std::size_t feed = 0; feed < _cuts; ++feed)
      {
        outing.Cut(feeds[feed], 2);
      }
      const std::size_t before = outing.Standing();
      int ticks = 0;
      while (outing.Standing() < before + 6 && ticks < 2000)
      {
        outing.simulation.Restore(outing.player);
        outing.Run(1);
        ++ticks;
      }
      return ticks;
    };
    Assert::IsTrue(ticksForSix(2) > ticksForSix(0) * 3 / 2);
  }

  TEST_METHOD(DyingAtThePrinterFailsTheOrderAndTheTripIsGone)
  {
    Outing outing({}, PrinterLand());
    outing.GoToPrinter();
    outing.simulation.Restore(outing.player, 0.0f);
    outing.Run(static_cast<int>(Game::OrderTuning{}.playerRespawnTicks) + 5);
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Failed && board.gateTrips == 0);
    Assert::IsTrue(outing.MetersFromHub() < Game::HUB_RADIUS_METERS);
  }

  TEST_METHOD(AFarOrderBroughtHomeEarnsATripAndTheGateIsShutWhileOneIsOut)
  {
    Outing outing({}, PrinterLand());
    const Game::OrderBoard& board = outing.director.Board();
    // The only site that is walked to is far out, so every offer is for it.
    Assert::IsTrue(board.offerCount == 1);
    static_cast<void>(outing.TakeAtTerminal());
    outing.StandAtGate(*outing.simulation.World().Hub().gate);
    outing.Run(3);
    Assert::IsTrue(board.stage == Game::OrderStage::Out && board.active.kind == Game::OrderKind::Clear && board.gateTrips == 1);

    outing.FellGarrison();
    outing.Run(1);
    Assert::IsTrue(board.stage == Game::OrderStage::Homeward && board.gateTrips == 1);
    Assert::IsFalse(board.hasFurther, L"Nobody is sent on to an island.");
    outing.simulation.Place(outing.player, outing.simulation.World().Hub().xMeters, outing.simulation.World().Hub().zMeters);
    outing.Run(1);
    Assert::IsTrue(board.lastEnding == Game::OrderEnding::Completed && board.gateTrips == 2);

    outing.director.SetGate(200, 7);
    Assert::IsTrue(board.gateTrips == Game::MOST_GATE_TRIPS);
  }

  TEST_METHOD(ANearOrderEarnsNoTrip)
  {
    Outing outing;
    Assert::IsTrue(outing.director.GateTrips() == 0, L"Land without an island has no trips to give.");
    static_cast<void>(outing.TakeAtTerminal());
    outing.FellGarrison();
    outing.Run(1);
    outing.simulation.Place(outing.player, outing.simulation.World().Hub().xMeters, outing.simulation.World().Hub().zMeters);
    outing.Run(1);
    Assert::IsTrue(outing.director.Board().completed == 1 && outing.director.GateTrips() == 0);
  }

  TEST_METHOD(TheGateOfAStationIsDeadUntilItsGeneratorsAllRun)
  {
    Game::OrderTuning tuning;
    // Nobody comes, so that this is about the gate alone.
    tuning.reliefTicks = 1000000;
    tuning.startTicks = 30;
    Outing outing(tuning, StationLand());
    outing.GoToStation();
    const Game::OrderBoard& board = outing.director.Board();
    const Game::Arena::SiteDesc station = outing.Station();
    Assert::IsTrue(board.gateTrips == 0);
    outing.StandAtGate(*station.gate);
    outing.Run(5);
    Assert::IsTrue(board.stage == Game::OrderStage::Out && outing.MetersFromHub() > 300.0f, L"The way back is shut.");

    outing.Cut(station.feeds[1], 30);
    Assert::IsTrue(board.feedsDone == 2);
    outing.Cut(station.feeds[0], 30);
    outing.Cut(station.feeds[2], 29);
    Assert::IsTrue(board.stage == Game::OrderStage::Out && board.feedsDone == 3);
    outing.Cut(station.feeds[2], 1);
    Assert::IsTrue(board.stage == Game::OrderStage::Homeward && board.feedsDone == 7 && !board.hasFurther);

    const std::uint16_t reward = board.active.reward;
    outing.StandAtGate(*station.gate);
    outing.Run(1);
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Completed && board.money == reward);
    Assert::IsTrue(outing.MetersFromHub() < Game::HUB_RADIUS_METERS && outing.Standing() == 0);
  }

  TEST_METHOD(SoldiersShutOffAGeneratorThatNobodyKeepsThemFrom)
  {
    Outing outing({}, StationLand());
    outing.GoToStation();
    const Game::OrderBoard& board = outing.director.Board();
    const Game::Arena::SiteDesc station = outing.Station();
    outing.Cut(station.feeds[0], 90);
    Assert::IsTrue(board.feedsDone == 1);
    // The player waits far off and is not hurt. The first soldier needs some ten seconds to walk there, and three to shut it off.
    bool wasAtRisk = false;
    int ticks = 0;
    while (board.feedsDone != 0 && ticks < 60 * 30)
    {
      outing.simulation.Place(outing.player, station.feeds[1].xMeters + 40.0f, station.feeds[1].zMeters);
      outing.simulation.Restore(outing.player);
      outing.Run(1);
      wasAtRisk = wasAtRisk || board.feedsAtRisk == 1;
      ++ticks;
    }
    Assert::IsTrue(board.feedsDone == 0 && wasAtRisk && board.feedsAtRisk == 0);
    Assert::IsTrue(ticks > 90, L"It takes them time.");
    Assert::IsTrue(ticks < 40 * 30, L"And not for ever.");
    // The generator can be started again.
    outing.FellGarrison();
    outing.Cut(station.feeds[0], 90);
    Assert::IsTrue(board.feedsDone == 1);
  }

  TEST_METHOD(AStationNeverRunsOutOfSoldiersAndNeverHasMoreThanTheOrderIsStrong)
  {
    Game::OrderTuning tuning;
    tuning.reliefTicks = 10;
    Outing outing(tuning, StationLand());
    outing.GoToStation();
    const Game::OrderBoard& board = outing.director.Board();
    for (int wave = 0; wave < 6; ++wave)
    {
      for (int second = 0; second < 5; ++second)
      {
        outing.simulation.Restore(outing.player);
        outing.Run(30);
      }
      Assert::IsTrue(outing.Standing() == board.active.strength);
      outing.FellGarrison();
      outing.Run(100);
    }
    // Bodies are stood up again.
    Assert::IsTrue(outing.director.Garrison().size() < 24);
  }

  TEST_METHOD(DyingOrTakingTooLongAtAStationStrandsNobody)
  {
    Game::OrderTuning tuning;
    tuning.limitTicks = 20;
    Outing outing(tuning, StationLand());
    outing.GoToStation();
    outing.Run(25);
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Failed);
    Assert::IsTrue(outing.MetersFromHub() > 300.0f);
    // The order has failed and the player is still there, so the gate has to work.
    outing.StandAtGate(*outing.Station().gate);
    outing.Run(1);
    Assert::IsTrue(outing.MetersFromHub() < Game::HUB_RADIUS_METERS);
  }

  TEST_METHOD(TheGateLeadsToTheIslandsInTurn)
  {
    Outing outing({}, StationLand(true));
    const Game::OrderBoard& board = outing.director.Board();
    outing.director.SetGate(3, 0);
    const std::vector<Game::Arena::SiteDesc>& sites = outing.simulation.World().Sites();
    for (const Game::SiteKitKind kit : {Game::SiteKitKind::Printer, Game::SiteKitKind::Station, Game::SiteKitKind::Printer})
    {
      Assert::IsTrue(sites[board.gateSite].kit == kit);
      const std::uint8_t next = board.gateSite;
      outing.StandAtGate(*outing.simulation.World().Hub().gate);
      outing.Run(1);
      Assert::IsTrue(board.active.site == next);
      outing.simulation.Restore(outing.player, 0.0f);
      outing.Run(static_cast<int>(Game::OrderTuning{}.playerRespawnTicks) + 5);
      Assert::IsTrue(board.stage == Game::OrderStage::None);
    }
    Assert::IsTrue(outing.director.NextIsland() == 1 && board.gateTrips == 0);
  }

  TEST_METHOD(ARecoverOrderIsOnlyForASiteWithAFabricatorAheadOnTheWayHome)
  {
    const Game::Arena land = RecoverLand();
    const std::vector<Game::Arena::SiteDesc>& sites = land.Sites();
    const std::optional<XMFLOAT2> from = Game::PackPlaceOf(land, sites[0]);
    Assert::IsTrue(from.has_value());
    Assert::AreEqual(180.0f, from.value_or(XMFLOAT2{}).x, 1.0e-3f);
    Assert::AreEqual(70.0f, from.value_or(XMFLOAT2{}).y, 1.0e-3f);
    // The same fabricator is far off the way home from the other pads.
    Assert::IsFalse(Game::PackPlaceOf(land, sites[1]).has_value());
    Assert::IsFalse(Game::PackPlaceOf(land, sites[2]).has_value());

    // One that stands behind the site as the carrier goes, or right beside the case, releases no pack worth the name.
    const auto landWith = [](const char* _fabricator)
    {
      return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 500, .cellsZ = 500, .spacingMeters = 2.0f}, 0.0f),
                                      Game::ParsePlaces(std::string("Hub 60 60 0\nPad.001 300 60 0\n") + _fabricator));
    };
    const Game::Arena behind = landWith("Fabricator.001 380 60 0\n");
    Assert::IsFalse(Game::PackPlaceOf(behind, behind.Sites()[0]).has_value());
    const Game::Arena beside = landWith("Fabricator.001 272 64 0\n");
    Assert::IsFalse(Game::PackPlaceOf(beside, beside.Sites()[0]).has_value());
    const Game::Arena aside = landWith("Fabricator.001 180 140 0\n");
    Assert::IsFalse(Game::PackPlaceOf(aside, aside.Sites()[0]).has_value());

    // And the board offers it there and nowhere else. Land without a fabricator has no such order at all.
    Outing outing({}, land);
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(board.offers[0].kind == Game::OrderKind::Recover && board.offers[0].site == 0);
    Assert::IsTrue(board.offers[1].kind == Game::OrderKind::Clear && board.offers[2].kind == Game::OrderKind::Clear);
    Outing plain;
    for (std::size_t offer = 0; offer < Game::BOARD_OFFERS; ++offer)
    {
      Assert::IsTrue(plain.director.Board().offers[offer].kind == Game::OrderKind::Clear);
    }
  }

  TEST_METHOD(NobodyHoldsTheSiteOfARecoverOrderAndItsCaseIsLiftedWithinReach)
  {
    Outing outing({}, RecoverLand());
    const Game::OrderBoard& board = outing.director.Board();
    const std::uint32_t revision = outing.director.Revision();
    // Without such an order there is no case to lift.
    Assert::IsFalse(outing.director.HandleCase(true, outing.simulation));

    const Game::OrderOffer offer = outing.TakeAtTerminal(0);
    Assert::IsTrue(offer.kind == Game::OrderKind::Recover);
    const XMFLOAT2 place = Game::CasePlaceOf(outing.simulation.World(), outing.SiteOf(offer));
    Assert::IsTrue(board.caseState == Game::CaseState::AtSite);
    Assert::AreEqual(place.x, board.caseXMeters, 1.0e-3f);
    Assert::AreEqual(place.y, board.caseZMeters, 1.0e-3f);
    // The case is the one the kit has, on the pad.
    Assert::IsTrue(std::hypot(place.x - outing.SiteOf(offer).xMeters, place.y - outing.SiteOf(offer).zMeters) <
                   Game::SITE_PAD_RADIUS_METERS);
    outing.Run(60);
    Assert::IsTrue(outing.Standing() == 0 && outing.director.Standing() == 0);

    // From the terminal it is out of reach, and a case that is not carried is not put down.
    Assert::IsFalse(outing.director.HandleCase(true, outing.simulation));
    Assert::IsFalse(outing.director.HandleCase(false, outing.simulation));
    outing.simulation.Place(outing.player, place.x + Game::CASE_REACH_METERS + 0.5f, place.y);
    Assert::IsFalse(outing.director.HandleCase(true, outing.simulation));
    Assert::IsTrue(board.caseState == Game::CaseState::AtSite);

    outing.simulation.Place(outing.player, place.x + 1.0f, place.y);
    const std::uint32_t before = outing.director.Revision();
    Assert::IsTrue(before != revision);
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    Assert::IsTrue(board.caseState == Game::CaseState::Carried);
    Assert::IsTrue(outing.director.Revision() != before);
    Assert::IsTrue(outing.simulation.Find(outing.player)->motion.carries);
    // It is lifted once.
    Assert::IsFalse(outing.director.HandleCase(true, outing.simulation));
  }

  TEST_METHOD(LiftingTheCaseReleasesThePackFromTheFabricatorOnce)
  {
    Outing outing({}, RecoverLand());
    const Game::OrderOffer offer = outing.TakeRecover();
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsFalse(board.packIsOut);
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    // The client is told where from: the fabricator itself.
    Assert::IsTrue(board.packIsOut);
    Assert::AreEqual(180.0f, board.packXMeters, 1.0e-3f);
    Assert::AreEqual(70.0f, board.packZMeters, 1.0e-3f);
    const std::uint32_t pack = Game::PackOf(offer.strength);
    Assert::IsTrue(outing.director.Standing() == pack && outing.Standing() == pack);
    // Runners only, around the fabricator and out of its walls, and every one of them awake.
    for (const Game::SoldierId id : outing.director.Garrison())
    {
      const Game::Soldier* body = outing.simulation.Find(id);
      Assert::IsTrue(body->kind == Game::BodyKind::Runner);
      Assert::IsTrue(std::hypot(body->motion.feet.x - 180.0f, body->motion.feet.z - 70.0f) < 12.0f);
      // On the side of it that the case was lifted on, so that its walls are in nobody's way.
      Assert::IsTrue(body->motion.feet.x > 180.0f);
      Assert::IsTrue(outing.director.IsAwake(id));
    }
    // They come: a second later every one of them is nearer to the player.
    std::vector<float> metersBefore;
    const auto metersOf = [&outing](Game::SoldierId _id)
    {
      const Game::Soldier* body = outing.simulation.Find(_id);
      const Game::Soldier* player = outing.simulation.Find(outing.player);
      return std::hypot(body->motion.feet.x - player->motion.feet.x, body->motion.feet.z - player->motion.feet.z);
    };
    for (const Game::SoldierId id : outing.director.Garrison())
    {
      metersBefore.push_back(metersOf(id));
    }
    outing.Run(30);
    std::size_t index = 0;
    for (const Game::SoldierId id : outing.director.Garrison())
    {
      Assert::IsTrue(metersOf(id) < metersBefore[index++] - 4.0f);
    }

    // Putting it down and lifting it again releases nobody else, and the board says the same of the pack all along.
    Assert::IsTrue(outing.director.HandleCase(false, outing.simulation));
    Assert::IsTrue(board.packIsOut && board.packXMeters == 180.0f && board.packZMeters == 70.0f);
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    Assert::IsTrue(board.packIsOut && board.packXMeters == 180.0f && board.packZMeters == 70.0f);
    Assert::IsTrue(outing.Standing() == pack && outing.simulation.Soldiers().size() == pack + 1);
  }

  TEST_METHOD(TheCaseThatIsPutDownLiesBehindThePlayerAndIsLiftedThere)
  {
    Outing outing({}, RecoverLand());
    (void)outing.TakeRecover();
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    outing.simulation.Place(outing.player, 240.0f, 90.0f);
    Assert::IsTrue(outing.director.HandleCase(false, outing.simulation));
    Assert::IsTrue(board.caseState == Game::CaseState::Down);
    // The player faces +Z.
    Assert::AreEqual(240.0f, board.caseXMeters, 1.0e-3f);
    Assert::AreEqual(90.0f - Game::CASE_BEHIND_METERS, board.caseZMeters, 1.0e-3f);
    Assert::IsFalse(outing.simulation.Find(outing.player)->motion.carries);

    // Not from where it lay at the site, and not from a few steps off.
    outing.simulation.Place(outing.player, 250.0f, 90.0f);
    Assert::IsFalse(outing.director.HandleCase(true, outing.simulation));
    outing.simulation.Place(outing.player, 241.0f, 90.0f);
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    Assert::IsTrue(board.caseState == Game::CaseState::Carried);
  }

  TEST_METHOD(TheCaseIsLaidBehindWhicheverWayThePlayerFacesAndNeverIntoAWall)
  {
    Outing outing({}, RecoverLand());
    (void)outing.TakeRecover();
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    const auto layFacing = [&](float _xMeters, float _zMeters, float _yawRadians)
    {
      outing.simulation.Place(outing.player, _xMeters, _zMeters);
      Game::SoldierCommand turn;
      turn.move = {.yawRadians = _yawRadians};
      outing.simulation.Command(outing.player, turn);
      outing.simulation.Step();
      Assert::IsTrue(outing.director.HandleCase(false, outing.simulation));
      const XMFLOAT3 feet = outing.simulation.Find(outing.player)->motion.feet;
      const XMFLOAT2 behind{feet.x - board.caseXMeters, feet.z - board.caseZMeters};
      Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
      return behind; // from the case to the feet
    };
    // Facing +X, the case is to the west.
    const XMFLOAT2 east = layFacing(240.0f, 90.0f, XM_PIDIV2);
    Assert::AreEqual(Game::CASE_BEHIND_METERS, east.x, 1.0e-3f);
    Assert::AreEqual(0.0f, east.y, 1.0e-3f);

    // Up against the north wall of the fabricator: from the north, the first place a body is pushed out of.
    float zMeters = 95.0f;
    const auto isFree = [&outing](float _zMeters)
    { return std::abs(XMVectorGetZ(outing.simulation.World().KeepClear(XMVectorSet(180.0f, 0.0f, _zMeters, 0.0f))) - _zMeters) < 1.0e-4f; };
    while (zMeters > 70.0f && isFree(zMeters - 0.05f))
    {
      zMeters -= 0.05f;
    }
    Assert::IsTrue(zMeters > 71.0f);
    // The back to the wall: it lies at the feet. The face to it: there is room behind.
    const XMFLOAT2 backToWall = layFacing(180.0f, zMeters, 0.0f);
    Assert::AreEqual(0.0f, std::hypot(backToWall.x, backToWall.y), 1.0e-3f);
    const XMFLOAT2 faceToWall = layFacing(180.0f, zMeters, XM_PI);
    Assert::AreEqual(-Game::CASE_BEHIND_METERS, faceToWall.y, 1.0e-3f);
  }

  TEST_METHOD(WhoeverCarriesTheCaseDoesNotSprintAndWhoeverPutItDownDoes)
  {
    Outing outing({}, RecoverLand());
    (void)outing.TakeRecover();
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    Game::SoldierCommand sprint;
    sprint.move = {.forward = 1.0f, .yawRadians = XM_PI, .buttons = Game::Button::SPRINT};
    const auto speedAfterASecond = [&]
    {
      for (int tick = 0; tick < 30; ++tick)
      {
        outing.simulation.Command(outing.player, sprint);
        outing.simulation.Step();
      }
      const XMFLOAT3 velocity = outing.simulation.Find(outing.player)->motion.velocity;
      return std::hypot(velocity.x, velocity.z);
    };
    Assert::AreEqual(Game::LIGHT_RUN_METERS_PER_SECOND, speedAfterASecond(), 1.0e-3f);
    Assert::IsTrue(outing.director.HandleCase(false, outing.simulation));
    Assert::AreEqual(Game::LIGHT_SPRINT_METERS_PER_SECOND, speedAfterASecond(), 1.0e-3f);
  }

  TEST_METHOD(TheCaseCarriedIntoTheHubCompletesTheOrderAndWalkingInWithoutItDoesNot)
  {
    Outing outing({}, RecoverLand());
    const Game::OrderOffer offer = outing.TakeRecover();
    const Game::OrderBoard& board = outing.director.Board();
    const Game::Arena::HubDesc hub = outing.simulation.World().Hub();

    // Home with empty hands, before the case was touched and after it was put down outside.
    outing.simulation.Place(outing.player, hub.xMeters, hub.zMeters);
    outing.Run(5);
    Assert::IsTrue(board.stage == Game::OrderStage::Out);
    outing.simulation.Place(outing.player, board.caseXMeters + 1.0f, board.caseZMeters);
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    outing.simulation.Place(outing.player, hub.xMeters + Game::HUB_RADIUS_METERS + 20.0f, hub.zMeters);
    Assert::IsTrue(outing.director.HandleCase(false, outing.simulation));
    outing.simulation.Place(outing.player, hub.xMeters, hub.zMeters);
    outing.Run(5);
    Assert::IsTrue(board.stage == Game::OrderStage::Out && board.money == 0);
    // No further order is offered from a Recover.
    Assert::IsFalse(board.hasFurther);

    outing.simulation.Place(outing.player, hub.xMeters + Game::HUB_RADIUS_METERS + 20.0f, hub.zMeters);
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    outing.Run(5);
    Assert::IsTrue(board.stage == Game::OrderStage::Out);
    outing.simulation.Place(outing.player, hub.xMeters + Game::HUB_RADIUS_METERS - 2.0f, hub.zMeters);
    outing.Run(2);
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Completed);
    Assert::IsTrue(board.money == offer.reward && board.lastPay == offer.reward && board.completed == 1);
    // The case is nobody's any more, the player's hands are free, and the pack is gone.
    Assert::IsTrue(board.caseState == Game::CaseState::None && !board.packIsOut);
    Assert::IsFalse(outing.simulation.Find(outing.player)->motion.carries);
    Assert::IsTrue(outing.Standing() == 0 && outing.director.Standing() == 0);
    // The next order near the hub is a Clear, and stands a garrison as it did before.
    Assert::IsTrue(board.offers[0].kind == Game::OrderKind::Clear);
  }

  TEST_METHOD(DyingWithTheCaseFailsTheOrderAndTheNextOneStartsWithItsOwnCase)
  {
    Outing outing({}, RecoverLand());
    (void)outing.TakeRecover();
    const Game::OrderBoard& board = outing.director.Board();
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    outing.simulation.Restore(outing.player, 0.0f);
    outing.Run(static_cast<int>(Game::OrderTuning{}.playerRespawnTicks) + 5);
    Assert::IsTrue(board.stage == Game::OrderStage::None && board.lastEnding == Game::OrderEnding::Failed);
    Assert::IsTrue(board.money == 0 && board.caseState == Game::CaseState::None && !board.packIsOut);
    Assert::IsFalse(outing.simulation.Find(outing.player)->motion.carries);
    Assert::IsTrue(outing.Standing() == 0);
    Assert::IsTrue(outing.MetersFromHub() < Game::HUB_RADIUS_METERS);
  }

  TEST_METHOD(ThePackReachesACarrierWhoWalksHomeAndDoesNotFight)
  {
    // The chase is the order (ADR-097): somebody who only walks is struck well before the hub.
    Outing outing({}, RecoverLand());
    (void)outing.TakeRecover();
    Assert::IsTrue(outing.director.HandleCase(true, outing.simulation));
    Game::SoldierCommand walk;
    // West, to the hub, with the key to sprint held down for nothing.
    walk.move = {.forward = 1.0f, .yawRadians = -XM_PIDIV2, .buttons = Game::Button::SPRINT};
    const float pointsBefore = Game::LIGHT_SHIELD_POINTS + Game::LIGHT_PLATING_POINTS;
    float points = pointsBefore;
    int ticks = 0;
    for (; ticks < 40 * static_cast<int>(Game::TICKS_PER_SECOND) && outing.director.Board().stage == Game::OrderStage::Out; ++ticks)
    {
      outing.simulation.Command(outing.player, walk);
      outing.Run(1);
      const Game::Soldier* player = outing.simulation.Find(outing.player);
      points = std::min(points, player->vitals.shieldPoints + player->vitals.platingPoints);
    }
    Assert::IsTrue(points < pointsBefore - 2.0f * Game::STRIKE.damagePoints);
  }
};

} // namespace GameLogicTests
