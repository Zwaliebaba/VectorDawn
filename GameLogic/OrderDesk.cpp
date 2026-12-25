#include "pch.h"

#include "OrderDesk.h"

#include <algorithm>
#include <cstddef>

namespace Game
{

namespace
{

// The wire names a site in one byte.
constexpr std::size_t MOST_SITES = 255;

// The rings end here, from the hub (ADR-092): at a run the first is up to about a minute out, the second up to two.
constexpr float NEAR_METERS = 360.0f;
constexpr float MIDDLE_METERS = 650.0f;

// In the order of `OrderRing`. The hardest orders are only far out.
constexpr std::array<StrengthRange, BOARD_OFFERS + 1> STRENGTHS = {
  StrengthRange{.weakest = WEAKEST_ORDER_STRENGTH, .strongest = 3}, StrengthRange{.weakest = 2, .strongest = 4},
  StrengthRange{.weakest = 3, .strongest = STRONGEST_ORDER_STRENGTH}, StrengthRange{.weakest = 3, .strongest = STRONGEST_ORDER_STRENGTH}};
static_assert(static_cast<std::size_t>(OrderRing::Island) == BOARD_OFFERS, "The board has a place for each ring that is walked to.");

} // namespace

OrderRing RingOf(float _metersFromHub) noexcept
{
  if (_metersFromHub <= NEAR_METERS)
  {
    return OrderRing::Near;
  }
  return _metersFromHub <= MIDDLE_METERS ? OrderRing::Middle : OrderRing::Far;
}

StrengthRange StrengthsOf(OrderRing _ring) noexcept
{
  return STRENGTHS[static_cast<std::size_t>(_ring)];
}

OrderDesk::OrderDesk(std::span<const OrderRing> _rings, std::uint64_t _seed, std::span<const std::uint8_t> _recoverSites)
  : m_random(_seed),
    m_rings(_rings.begin(), _rings.begin() + static_cast<std::ptrdiff_t>(std::min(_rings.size(), MOST_SITES))),
    m_recoverSites(_recoverSites.begin(), _recoverSites.end())
{
  const auto walkedTo =
    static_cast<std::size_t>(std::ranges::count_if(m_rings, [](OrderRing _ring) { return _ring != OrderRing::Island; }));
  const std::size_t count = std::min(walkedTo, BOARD_OFFERS);
  for (std::size_t index = 0; index < count; ++index)
  {
    m_offers[index] = Make(index);
    m_offerCount = index + 1;
  }
}

bool OrderDesk::Take(std::size_t _index, OrderOffer& _outOffer) noexcept
{
  if (_index >= m_offerCount)
  {
    return false;
  }
  _outOffer = m_offers[_index];
  m_takenSites[1] = m_takenSites[0];
  m_takenSites[0] = _outOffer.site;
  m_takenCount = std::min<std::size_t>(m_takenCount + 1, m_takenSites.size());
  m_offers[_index] = Make(_index);
  return true;
}

bool OrderDesk::WasTaken(std::uint8_t _site) const noexcept
{
  return std::find(m_takenSites.begin(), m_takenSites.begin() + static_cast<std::ptrdiff_t>(m_takenCount), _site) !=
         m_takenSites.begin() + static_cast<std::ptrdiff_t>(m_takenCount);
}

OrderOffer OrderDesk::Make(std::size_t _index) noexcept
{
  // The place being filled does not count as offered while its new offer is made.
  const auto isFree = [this, _index](std::uint8_t _site, bool _mayRepeat)
  {
    const bool isOfferedElsewhere = std::ranges::any_of(Offers(), [this, _site, _index](const OrderOffer& _offer)
                                                        { return &_offer != &m_offers[_index] && _offer.site == _site; });
    return !isOfferedElsewhere && (_mayRepeat || !WasTaken(_site));
  };

  // Each place on the board has its own ring. Start anywhere and take the first site of that ring that is
  // free, or of any ring where it has none. With too few sites to keep away from the last two orders, the
  // site of an order taken before may come again, but never one that is on the board.
  struct Search
  {
    bool isAnyRing;
    bool mayRepeat;
  };
  constexpr std::array<Search, 3> SEARCHES = {Search{.isAnyRing = false, .mayRepeat = false}, Search{.isAnyRing = true, .mayRepeat = false},
                                              Search{.isAnyRing = true, .mayRepeat = true}};
  const auto ring = static_cast<OrderRing>(_index);
  const auto first = static_cast<std::size_t>(m_random.Next() % static_cast<std::uint32_t>(m_rings.size()));
  std::uint8_t site = static_cast<std::uint8_t>(first);
  bool found = false;
  // Near the hub, where the way home is short enough to carry a case, a Recover and a Clear come in turn (ADR-097).
  // When it is the Recover's turn the site is one that can have it, if any is free: otherwise its turn waits.
  OrderKind kind = OrderKind::Clear;
  if (ring == OrderRing::Near)
  {
    for (std::size_t step = 0; m_nextIsRecover && step < m_rings.size() && !found; ++step)
    {
      const auto candidate = static_cast<std::uint8_t>((first + step) % m_rings.size());
      if (m_rings[candidate] == OrderRing::Near && std::ranges::find(m_recoverSites, candidate) != m_recoverSites.end() &&
          isFree(candidate, false))
      {
        site = candidate;
        found = true;
        kind = OrderKind::Recover;
      }
    }
    m_nextIsRecover = !found && !m_recoverSites.empty();
  }
  for (const Search& search : SEARCHES)
  {
    for (std::size_t step = 0; step < m_rings.size() && !found; ++step)
    {
      const auto candidate = static_cast<std::uint8_t>((first + step) % m_rings.size());
      if (m_rings[candidate] != OrderRing::Island && (search.isAnyRing || m_rings[candidate] == ring) &&
          isFree(candidate, search.mayRepeat))
      {
        site = candidate;
        found = true;
      }
    }
  }

  // No two offers of one strength where that can be helped: a board of three alike is no choice.
  const StrengthRange strengths = StrengthsOf(m_rings[site]);
  const std::uint32_t choices = strengths.strongest - strengths.weakest + 1U;
  auto strength = static_cast<std::uint8_t>(strengths.weakest + m_random.Next() % choices);
  for (std::uint32_t step = 0; step < choices; ++step)
  {
    const bool isOnBoard = std::ranges::any_of(Offers(), [this, strength, _index](const OrderOffer& _offer)
                                               { return &_offer != &m_offers[_index] && _offer.strength == strength; });
    if (!isOnBoard)
    {
      break;
    }
    strength = strength == strengths.strongest ? strengths.weakest : static_cast<std::uint8_t>(strength + 1);
  }

  return {.kind = kind, .site = site, .strength = strength, .reward = static_cast<std::uint16_t>(strength * REWARD_PER_STRENGTH)};
}

} // namespace Game
