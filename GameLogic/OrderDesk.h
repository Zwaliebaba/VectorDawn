#pragma once

#include "Order.h"
#include "Random.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// How far a site lies from the hub in a straight line, and so how strong an order for it may be (ADR-092).
enum class OrderRing : std::uint8_t
{
  Near,
  Middle,
  Far,
  Island // behind the jump gate: never on the board, whatever the distance (ADR-094)
};

/// The ring a site at this distance from the hub is in.
[[nodiscard]] OrderRing RingOf(float _metersFromHub) noexcept;

/// The weakest and the strongest order there is for a site of a ring.
struct StrengthRange
{
  std::uint8_t weakest = 0;
  std::uint8_t strongest = 0;
};
[[nodiscard]] StrengthRange StrengthsOf(OrderRing _ring) noexcept;

/// Makes the offers of the board (Design/04-first-outing.md, section 4): three at a time where there
/// are sites enough, never two for one site, and none for the site of either of the last two orders
/// taken, so that the next order is somewhere else than the last. One is near the hub, one further out
/// and one far out, where there are sites for it. Offers are generated, never written.
class OrderDesk
{
public:
  /// `_rings` has the ring of each site, in the order of the sites. `_recoverSites` are the numbers of the sites a
  /// Recover order can be for (ADR-097): the offer near the hub is a Recover for one of them and a Clear in turn, the
  /// Recover first.
  OrderDesk(std::span<const OrderRing> _rings, std::uint64_t _seed, std::span<const std::uint8_t> _recoverSites = {});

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
  std::vector<OrderRing> m_rings;
  std::vector<std::uint8_t> m_recoverSites;
  bool m_nextIsRecover = true; // of the offers near the hub
  std::array<OrderOffer, BOARD_OFFERS> m_offers{};
  std::size_t m_offerCount = 0;
  // The sites of the last two orders taken, the newest first.
  std::array<std::uint8_t, 2> m_takenSites{};
  std::size_t m_takenCount = 0;
};

} // namespace Game
