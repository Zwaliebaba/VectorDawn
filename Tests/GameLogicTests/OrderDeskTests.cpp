#include "pch.h"

#include "OrderDesk.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

// Eight sites, the board's three rings among them more than once.
constexpr std::array<Game::OrderRing, 8> RINGS = {Game::OrderRing::Near,   Game::OrderRing::Far,  Game::OrderRing::Middle,
                                                  Game::OrderRing::Near,   Game::OrderRing::Near, Game::OrderRing::Middle,
                                                  Game::OrderRing::Middle, Game::OrderRing::Far};

[[nodiscard]] bool IsStrengthOf(const Game::OrderOffer& _offer, Game::OrderRing _ring)
{
  const Game::StrengthRange range = Game::StrengthsOf(_ring);
  return _offer.strength >= range.weakest && _offer.strength <= range.strongest;
}

} // namespace

TEST_CLASS(OrderDeskTests)
{
public:
  TEST_METHOD(ThreeOffersStandForThreeSitesAtThreeStrengths)
  {
    for (std::uint64_t seed = 1; seed <= 50; ++seed)
    {
      const Game::OrderDesk desk(RINGS, seed);
      const std::span<const Game::OrderOffer> offers = desk.Offers();
      Assert::IsTrue(offers.size() == Game::BOARD_OFFERS);
      std::set<std::uint8_t> sites;
      std::set<std::uint8_t> strengths;
      for (const Game::OrderOffer& offer : offers)
      {
        Assert::IsTrue(offer.kind == Game::OrderKind::Clear);
        Assert::IsTrue(offer.site < 8);
        Assert::IsTrue(offer.strength >= Game::WEAKEST_ORDER_STRENGTH && offer.strength <= Game::STRONGEST_ORDER_STRENGTH);
        Assert::IsTrue(offer.reward == offer.strength * Game::REWARD_PER_STRENGTH);
        sites.insert(offer.site);
        strengths.insert(offer.strength);
      }
      Assert::IsTrue(sites.size() == Game::BOARD_OFFERS);
      Assert::IsTrue(strengths.size() == Game::BOARD_OFFERS);
    }
  }

  TEST_METHOD(ATakenOfferIsReplacedAwayFromTheLastTwoOrdersAndFromTheBoard)
  {
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
      Game::OrderDesk desk(RINGS, seed);
      std::uint8_t last = 0xFF;
      std::uint8_t before = 0xFF;
      for (std::size_t order = 0; order < 60; ++order)
      {
        const std::size_t index = order % Game::BOARD_OFFERS;
        const Game::OrderOffer wanted = desk.Offers()[index];
        Game::OrderOffer taken;
        Assert::IsTrue(desk.Take(index, taken));
        Assert::IsTrue(taken == wanted);
        // The order that was taken is never for the site of the one before it: the board held none.
        Assert::IsTrue(taken.site != last);
        before = last;
        last = taken.site;

        std::set<std::uint8_t> sites;
        std::set<std::uint8_t> strengths;
        for (const Game::OrderOffer& offer : desk.Offers())
        {
          sites.insert(offer.site);
          strengths.insert(offer.strength);
        }
        Assert::IsTrue(sites.size() == Game::BOARD_OFFERS);
        Assert::IsTrue(strengths.size() == Game::BOARD_OFFERS);
        // The new offer keeps away from where the last two orders went.
        Assert::IsTrue(desk.Offers()[index].site != last && desk.Offers()[index].site != before);
      }
    }
  }

  TEST_METHOD(EverySiteAndEveryStrengthComesUp)
  {
    Game::OrderDesk desk(RINGS, 7);
    std::set<std::uint8_t> sites;
    std::set<std::uint8_t> strengths;
    for (std::size_t order = 0; order < 200; ++order)
    {
      Game::OrderOffer taken;
      Assert::IsTrue(desk.Take(order % Game::BOARD_OFFERS, taken));
      sites.insert(taken.site);
      strengths.insert(taken.strength);
    }
    Assert::IsTrue(sites.size() == 8);
    Assert::IsTrue(strengths.size() == 5);
  }

  TEST_METHOD(TheRingsFollowTheDistanceAndTheHardestOrdersAreFarOut)
  {
    Assert::IsTrue(Game::RingOf(0.0f) == Game::OrderRing::Near && Game::RingOf(357.0f) == Game::OrderRing::Near);
    Assert::IsTrue(Game::RingOf(399.0f) == Game::OrderRing::Middle && Game::RingOf(616.0f) == Game::OrderRing::Middle);
    Assert::IsTrue(Game::RingOf(687.0f) == Game::OrderRing::Far && Game::RingOf(2000.0f) == Game::OrderRing::Far);
    Assert::IsTrue(Game::StrengthsOf(Game::OrderRing::Near).weakest == Game::WEAKEST_ORDER_STRENGTH);
    Assert::IsTrue(Game::StrengthsOf(Game::OrderRing::Middle).strongest < Game::STRONGEST_ORDER_STRENGTH);
    Assert::IsTrue(Game::StrengthsOf(Game::OrderRing::Far).strongest == Game::STRONGEST_ORDER_STRENGTH);
  }

  TEST_METHOD(TheBoardAlwaysHasOneOrderNearOneFurtherAndOneFar)
  {
    // As many sites of each ring as the deployed land has.
    std::vector<Game::OrderRing> rings(9, Game::OrderRing::Near);
    rings.insert(rings.end(), 6, Game::OrderRing::Middle);
    rings.insert(rings.end(), 5, Game::OrderRing::Far);
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
      Game::OrderDesk desk(rings, seed);
      for (std::size_t order = 0; order < 60; ++order)
      {
        for (std::size_t index = 0; index < Game::BOARD_OFFERS; ++index)
        {
          const Game::OrderOffer& offer = desk.Offers()[index];
          Assert::IsTrue(rings[offer.site] == static_cast<Game::OrderRing>(index));
          Assert::IsTrue(IsStrengthOf(offer, rings[offer.site]));
        }
        // Somebody who only ever takes the far order finds a new one there each time.
        Game::OrderOffer taken;
        Assert::IsTrue(desk.Take(Game::BOARD_OFFERS - 1, taken));
      }
    }
  }

  TEST_METHOD(ARingWithoutASiteTakesOneOfAnotherRingAtThatRingsStrength)
  {
    const std::vector<Game::OrderRing> rings(8, Game::OrderRing::Near);
    Game::OrderDesk desk(rings, 3);
    for (std::size_t order = 0; order < 40; ++order)
    {
      Assert::IsTrue(desk.Offers().size() == Game::BOARD_OFFERS);
      for (const Game::OrderOffer& offer : desk.Offers())
      {
        Assert::IsTrue(IsStrengthOf(offer, Game::OrderRing::Near));
      }
      Game::OrderOffer taken;
      Assert::IsTrue(desk.Take(order % Game::BOARD_OFFERS, taken));
    }
  }

  TEST_METHOD(NoOrderIsEverForAnIsland)
  {
    // The island stands between the others, and there are fewer of them than the board has places.
    const std::array<Game::OrderRing, 3> rings = {Game::OrderRing::Near, Game::OrderRing::Island, Game::OrderRing::Far};
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
      Game::OrderDesk desk(rings, seed);
      for (std::size_t order = 0; order < 20; ++order)
      {
        Assert::IsTrue(desk.Offers().size() == 2);
        for (const Game::OrderOffer& offer : desk.Offers())
        {
          Assert::IsTrue(rings[offer.site] != Game::OrderRing::Island);
        }
        Game::OrderOffer taken;
        Assert::IsTrue(desk.Take(0, taken));
      }
    }
  }

  TEST_METHOD(NearTheHubARecoverAndAClearComeInTurnWhereACaseCanBeCarriedHome)
  {
    // The first and the fourth site are near the hub and can have a Recover order, and the fifth is near and cannot.
    // The second is on the list and far from the hub, and gets none.
    constexpr std::array<std::uint8_t, 3> RECOVER_SITES = {0, 3, 1};
    Game::OrderDesk desk(RINGS, 0x5EEDULL, RECOVER_SITES);
    bool lastWasRecover = false;
    int recovers = 0;
    Assert::IsTrue(desk.Offers()[0].kind == Game::OrderKind::Recover);
    for (int taken = 0; taken < 200; ++taken)
    {
      for (std::size_t place = 0; place < desk.Offers().size(); ++place)
      {
        const Game::OrderOffer& offer = desk.Offers()[place];
        // Never far from the hub, whatever the list says, and never at a site that is not on it.
        Assert::IsTrue(offer.kind == Game::OrderKind::Clear ||
                       (offer.kind == Game::OrderKind::Recover && (offer.site == 0 || offer.site == 3)));
        Assert::IsTrue(IsStrengthOf(offer, RINGS[offer.site]));
      }
      // The offer near the hub is never a Recover twice running, and a Recover is nowhere else on the board.
      const Game::OrderOffer near = desk.Offers()[0];
      Assert::IsFalse(lastWasRecover && near.kind == Game::OrderKind::Recover);
      Assert::IsTrue(desk.Offers()[1].kind == Game::OrderKind::Clear && desk.Offers()[2].kind == Game::OrderKind::Clear);
      lastWasRecover = near.kind == Game::OrderKind::Recover;
      recovers += lastWasRecover ? 1 : 0;
      Game::OrderOffer offer;
      Assert::IsTrue(desk.Take(0, offer));
    }
    // Every other time where a site for it is free, which with two such sites and three near ones is not always.
    Assert::IsTrue(recovers >= 60 && recovers <= 100);
  }

  TEST_METHOD(TheSameSeedMakesTheSameBoard)
  {
    Game::OrderDesk one(RINGS, 99);
    Game::OrderDesk other(RINGS, 99);
    for (std::size_t order = 0; order < 20; ++order)
    {
      Game::OrderOffer fromOne;
      Game::OrderOffer fromOther;
      Assert::IsTrue(one.Take(order % Game::BOARD_OFFERS, fromOne));
      Assert::IsTrue(other.Take(order % Game::BOARD_OFFERS, fromOther));
      Assert::IsTrue(fromOne == fromOther);
    }
  }

  TEST_METHOD(FewSitesGiveFewOffersAndNeverTwoForOneSite)
  {
    const Game::OrderDesk none({}, 1);
    Assert::IsTrue(none.Offers().empty());

    constexpr std::array<Game::OrderRing, 2> TWO = {Game::OrderRing::Near, Game::OrderRing::Near};
    Game::OrderDesk two(TWO, 1);
    Assert::IsTrue(two.Offers().size() == 2);
    for (std::size_t order = 0; order < 20; ++order)
    {
      Game::OrderOffer taken;
      Assert::IsTrue(two.Take(order % 2, taken));
      Assert::IsTrue(two.Offers().size() == 2);
      Assert::IsTrue(two.Offers()[0].site != two.Offers()[1].site);
    }
    Game::OrderOffer taken;
    Assert::IsFalse(two.Take(2, taken));
  }
};

} // namespace GameLogicTests
