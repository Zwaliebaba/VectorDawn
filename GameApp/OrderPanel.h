#pragma once

#include "Arena.h"
#include "Hud.h"
#include "Motion.h"
#include "Order.h"
#include "OverlayVertex.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Game
{

/// Where the parts of the terminal's panel are in a picture of one size.
struct OrderPanelLayout
{
  float scale = 1.0f; // as the HUD's: one at a picture 1080 pixels high
  HudRect panel;
  std::array<HudRect, BOARD_OFFERS> rows;               // one for each offer, from the top
  std::array<HudRect, MODULES_FOR_SALE.size()> modules; // one for each module, from the left, below the offers
};

/// Lay the panel out for a picture: in the middle, with a row for each offer.
[[nodiscard]] OrderPanelLayout LayOutOrderPanel(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept;

/// The panel of the terminal (ADR-037; Design/04-first-outing.md, section 4): it opens over the
/// picture, the mouse moves a pointer on it instead of the camera, and a click on an offer asks the
/// server for it. Below the offers are the modules, bought the same way (ADR-045). The game does not pause behind it. It holds whether it is open and where the pointer
/// is, and makes triangles; it draws nothing and sends nothing.
class OrderPanel
{
public:
  [[nodiscard]] bool IsOpen() const noexcept
  {
    return m_isOpen;
  }
  /// Open it with the pointer in the middle of a picture of this size.
  void Open(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept;
  void Close() noexcept
  {
    m_isOpen = false;
  }

  /// The buttons the soldier is given on a tick, of those that are down. While the panel is open the
  /// buttons are the panel's and the soldier gets none. A button that does something on its press
  /// (fire, jump, dash and the modules) and is still down from then stays the panel's after it closes,
  /// until it is let go: the click that takes an order is not also a burst. Sprint is not such a button.
  [[nodiscard]] std::uint8_t ButtonsFor(std::uint8_t _down) noexcept;

  /// Move the pointer by what the mouse moved, in its counts, and keep it in the picture.
  void MovePointer(float _xCounts, float _yCounts, std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept;
  [[nodiscard]] float PointerX() const noexcept
  {
    return m_pointerX;
  }
  [[nodiscard]] float PointerY() const noexcept
  {
    return m_pointerY;
  }

  /// The offer the pointer is on, if a click there would ask for it: the panel is open, the board is
  /// open, and that offer stands.
  [[nodiscard]] std::optional<std::size_t> Pointed(std::uint32_t _widthPixels, std::uint32_t _heightPixels,
                                                   const OrderBoard& _board) const noexcept;

  /// The module the pointer is on, if a click there would ask for it: the panel is open, the player
  /// does not own that module and has its price. An order that is out does not stand in the way.
  [[nodiscard]] std::optional<ModuleKind> PointedModule(std::uint32_t _widthPixels, std::uint32_t _heightPixels,
                                                        const OrderBoard& _board) const noexcept;

  /// Add the panel to an overlay for a picture of this size. Nothing while it is closed.
  void Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, const OrderBoard& _board, const Arena& _arena,
             std::vector<Neuron::OverlayVertex>& _vertices) const;

private:
  float m_pointerX = 0.0f;
  float m_pointerY = 0.0f;
  bool m_isOpen = false;
  std::uint8_t m_heldButtons = 0; // down since the panel was open, and not the soldier's until let go
};

} // namespace Game
