#include "pch.h"

#include "OrderDesk.h"

#include <cstddef>
#include <cstdint>
#include <set>
#include <span>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

TEST_CLASS(OrderDeskTests)
{
public:
  TEST_METHOD(ThreeOffersStandForThreeSitesAtThreeStrengths)
  {
    for (std::uint64_t seed = 1; seed <= 50; ++seed)
    {
      const Game::OrderDesk desk(8, seed);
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
      Game::OrderDesk desk(8, seed);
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
    Game::OrderDesk desk(8, 7);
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

  TEST_METHOD(TheSameSeedMakesTheSameBoard)
  {
    Game::OrderDesk one(8, 99);
    Game::OrderDesk other(8, 99);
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
    const Game::OrderDesk none(0, 1);
    Assert::IsTrue(none.Offers().empty());

    Game::OrderDesk two(2, 1);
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
