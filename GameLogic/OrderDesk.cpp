#include "pch.h"

#include "OrderDesk.h"

#include <algorithm>

namespace Game
{

namespace
{

// The wire names a site in one byte.
constexpr std::size_t MOST_SITES = 255;
constexpr std::uint32_t STRENGTHS = STRONGEST_ORDER_STRENGTH - WEAKEST_ORDER_STRENGTH + 1U;

} // namespace

OrderDesk::OrderDesk(std::size_t _siteCount, std::uint64_t _seed)
  : m_random(_seed),
    m_siteCount(std::min(_siteCount, MOST_SITES))
{
  const std::size_t count = std::min(m_siteCount, BOARD_OFFERS);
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

  // Start anywhere and take the first site that is free. With too few sites to keep away from the last
  // two orders, the site of an order taken before may come again, but never one that is on the board.
  const auto first = static_cast<std::size_t>(m_random.Next() % static_cast<std::uint32_t>(m_siteCount));
  std::uint8_t site = static_cast<std::uint8_t>(first);
  bool found = false;
  for (const bool mayRepeat : {false, true})
  {
    for (std::size_t step = 0; step < m_siteCount && !found; ++step)
    {
      const auto candidate = static_cast<std::uint8_t>((first + step) % m_siteCount);
      if (isFree(candidate, mayRepeat))
      {
        site = candidate;
        found = true;
      }
    }
  }

  // No two offers of one strength where that can be helped: a board of three alike is no choice.
  auto strength = static_cast<std::uint8_t>(WEAKEST_ORDER_STRENGTH + m_random.Next() % STRENGTHS);
  for (std::uint32_t step = 0; step < STRENGTHS; ++step)
  {
    const bool isOnBoard = std::ranges::any_of(Offers(), [this, strength, _index](const OrderOffer& _offer)
                                               { return &_offer != &m_offers[_index] && _offer.strength == strength; });
    if (!isOnBoard)
    {
      break;
    }
    strength = strength == STRONGEST_ORDER_STRENGTH ? WEAKEST_ORDER_STRENGTH : static_cast<std::uint8_t>(strength + 1);
  }

  return {
    .kind = OrderKind::Clear, .site = site, .strength = strength, .reward = static_cast<std::uint16_t>(strength * REWARD_PER_STRENGTH)};
}

} // namespace Game
