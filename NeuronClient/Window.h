#pragma once

#include "WindowsHeaders.h"

#include <array>
#include <cstdint>
#include <string>

namespace Neuron
{

/// The game's one top-level window: a resizable desktop window that the swap chain presents into (ADR-012).
/// It keeps the little input state a free camera needs. Real input arrives with the playable loop.
class Window
{
public:
  struct Desc
  {
    std::wstring title;
    std::uint32_t widthPixels = 1280; // of the client area, at the monitor's scale
    std::uint32_t heightPixels = 720;
  };

  /// How far the mouse moved while the right button was held.
  struct MouseDelta
  {
    std::int32_t xPixels = 0;
    std::int32_t yPixels = 0;
  };

  explicit Window(const Desc& _desc);
  ~Window();

  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  Window(Window&&) = delete;
  Window& operator=(Window&&) = delete;

  /// Handle everything the system has queued for this thread. False once the window has been closed.
  [[nodiscard]] bool PumpMessages();

  [[nodiscard]] HWND Handle() const noexcept
  {
    return m_handle;
  }
  [[nodiscard]] std::uint32_t WidthPixels() const noexcept
  {
    return m_widthPixels;
  }
  [[nodiscard]] std::uint32_t HeightPixels() const noexcept
  {
    return m_heightPixels;
  }
  /// A minimized window has no area to draw into.
  [[nodiscard]] bool IsMinimized() const noexcept
  {
    return m_widthPixels == 0 || m_heightPixels == 0;
  }

  /// Whether a key is held, by its virtual-key code. No key is held while the window is not focused.
  [[nodiscard]] bool IsKeyDown(std::uint32_t _virtualKey) const noexcept;

  /// The mouse movement gathered since the last call, which this call resets.
  [[nodiscard]] MouseDelta TakeMouseDelta() noexcept;

  /// Ask the window to close, as its close button does.
  void Close() noexcept;

private:
  static constexpr std::size_t KEY_COUNT = 256;

  static LRESULT CALLBACK Procedure(HWND _handle, UINT _message, WPARAM _wParam, LPARAM _lParam);
  [[nodiscard]] LRESULT OnMessage(UINT _message, WPARAM _wParam, LPARAM _lParam);

  HWND m_handle = nullptr;
  std::uint32_t m_widthPixels = 0;
  std::uint32_t m_heightPixels = 0;
  std::array<bool, KEY_COUNT> m_keyDown{};
  MouseDelta m_mouseDelta;
  POINT m_lastMouse{};
  bool m_looking = false;
};

} // namespace Neuron
