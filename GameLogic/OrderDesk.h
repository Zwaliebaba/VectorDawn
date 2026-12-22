#pragma once

#include "Order.h"
#include "Random.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Game
{

/// Makes the offers of the board (Design/04-first-outing.md, section 4): three at a time where there
/// are sites enough, never two for one site, and none for the site of either of the last two orders
/// taken, so that the next order is somewhere else than the last. Offers are generated, never written.
class OrderDesk
{
public:
  OrderDesk(std::size_t _siteCount, std::uint64_t _seed);

  /// The offers that stand.
  [[nodiscard]] std::span<const OrderOffer> Offers() const noexcept
  {
    return std::span<const OrderOffer>(m_offers).first(m_offerCount);
  }

  /// Take an offer off the board and put a new one in its place. False when there is no such offer.
  [[nodiscard]] bool Take(std::size_t _index, OrderOffer& _outOffer) noexcept;

private:
  [[nodiscard]] bool WasTaken(std::uint8_t _site) const noexcept;
  // A new offer for the place `_index` on the board, which holds nothing that counts while it is made.
  [[nodiscard]] OrderOffer Make(std::size_t _index) noexcept;

  Random m_random;
  std::size_t m_siteCount;
  std::array<OrderOffer, BOARD_OFFERS> m_offers{};
  std::size_t m_offerCount = 0;
  // The sites of the last two orders taken, the newest first.
  std::array<std::uint8_t, 2> m_takenSites{};
  std::size_t m_takenCount = 0;
};

} // namespace Game
