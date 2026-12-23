#pragma once

#include "HudPaint.h"
#include "OverlayVertex.h"
#include "PanelPointer.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace Game
{

/// What can be chosen on the menu.
enum class LeaveChoice : std::uint8_t
{
  Resume,
  Quit
};

/// Where the parts of the menu are in a picture of one size.
struct LeaveMenuLayout
{
  float scale = 1.0f; // as the HUD's: one at a picture 1080 pixels high
  HudRect plate;
  HudRect resume;
  HudRect quit; // below it
};

/// Lay the menu out for a picture, in the middle of it.
[[nodiscard]] LeaveMenuLayout LayOutLeaveMenu(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept;

/// The menu that Escape opens (ADR-087): back to the game, or out of it. As with the terminal's panel the mouse
/// moves a pointer on it, the soldier stands still, and the game does not pause. It makes triangles; it draws
/// nothing and closes no window.
class LeaveMenu
{
public:
  [[nodiscard]] bool IsOpen() const noexcept
  {
    return m_pointer.IsOpen();
  }
  /// Open it with the pointer on Resume, so that a click that was meant for the fight does not quit.
  void Open(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept;
  void Close() noexcept
  {
    m_pointer.Close();
  }

  /// The mouse and the buttons while the menu is open.
  [[nodiscard]] PanelPointer& Pointer() noexcept
  {
    return m_pointer;
  }

  /// The choice the pointer is on, if a click there would make it.
  [[nodiscard]] std::optional<LeaveChoice> Pointed(std::uint32_t _widthPixels, std::uint32_t _heightPixels) const noexcept;

  /// Add the menu to an overlay for a picture of this size. Nothing while it is closed.
  void Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, std::vector<Neuron::OverlayVertex>& _vertices) const;

private:
  PanelPointer m_pointer;
};

} // namespace Game
