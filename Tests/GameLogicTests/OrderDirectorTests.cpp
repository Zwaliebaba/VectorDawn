#include "pch.h"

#include "OrderDirector.h"

#include "GroundFile.h"
#include "SiteKit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

// Orders played by a test: it stands the player where it likes and fells whom it likes.
struct Outing
{
  explicit Outing(const Game::OrderTuning& _tuning = {})
    : simulation(OrderLand()),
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
    const Game::Arena::HubDesc hub = simulation.World().Hub().value_or(Game::Arena::HubDesc{});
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
    const Game::Arena::HubDesc hub = simulation.World().Hub().value_or(Game::Arena::HubDesc{});
    return std::hypot(body->motion.feet.x - hub.xMeters, body->motion.feet.z - hub.zMeters);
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
    const Game::Arena::HubDesc hub = world.Hub().value_or(Game::Arena::HubDesc{});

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
      // Within a step or two of a piece of cover, and not in it.
      const float meters = metersToCover(outing.simulation.Find(garrison[member])->motion.feet);
      Assert::IsTrue(meters > 0.2f && meters < 2.5f);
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
    const Game::Arena::HubDesc hub = outing.simulation.World().Hub().value_or(Game::Arena::HubDesc{});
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

    const Game::Arena::HubDesc hub = outing.simulation.World().Hub().value_or(Game::Arena::HubDesc{});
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
    const Game::Arena::HubDesc hub = outing.simulation.World().Hub().value_or(Game::Arena::HubDesc{});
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
};

} // namespace GameLogicTests
