#pragma once

#include "HudPaint.h"
#include "OverlayVertex.h"

#include <cstdint>
#include <vector>

namespace Game
{

/// What a panel over the picture takes from the soldier while it is open (ADR-037, ADR-087): the mouse, which
/// moves a pointer on it instead of the camera, and the buttons.
class PanelPointer
{
public:
  [[nodiscard]] bool IsOpen() const noexcept
  {
    return m_isOpen;
  }
  /// Open the panel with the pointer at a point of the picture.
  void Open(float _x, float _y) noexcept;
  void Close() noexcept
  {
    m_isOpen = false;
  }

  /// The buttons the soldier is given on a tick, of those that are down. While the panel is open the
  /// buttons are the panel's and the soldier gets none. A button that does something on its press
  /// (fire, jump, dash and the modules) and is still down from then stays the panel's after it closes,
  /// until it is let go: the click on a panel is not also a burst. Sprint is not such a button.
  [[nodiscard]] std::uint8_t ButtonsFor(std::uint8_t _down) noexcept;

  /// Move the pointer by what the mouse moved, in its counts, and keep it in the picture.
  void Move(float _xCounts, float _yCounts, std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept;
  [[nodiscard]] float X() const noexcept
  {
    return m_x;
  }
  [[nodiscard]] float Y() const noexcept
  {
    return m_y;
  }
  /// Whether the pointer is on a part of the picture.
  [[nodiscard]] bool IsOn(const HudRect& _rect) const noexcept;

  /// Add the pointer to an overlay: an arrowhead with its tip at the point.
  void Build(float _scale, std::vector<Neuron::OverlayVertex>& _vertices) const;

private:
  float m_x = 0.0f;
  float m_y = 0.0f;
  bool m_isOpen = false;
  std::uint8_t m_heldButtons = 0; // down since the panel was open, and not the soldier's until let go
};

} // namespace Game
