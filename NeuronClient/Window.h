#pragma once

#include "WindowsHeaders.h"

#include <array>
#include <cstdint>
#include <string>

namespace Neuron
{

/// The game's one top-level window, which the swap chain presents into (ADR-012): borderless over a whole
/// monitor, or a resizable desktop window with the system's frame.
/// It keeps the input state the game reads each frame: which keys and mouse buttons are held, and how far the mouse moved.
class Window
{
public:
  enum class Style : std::uint8_t
  {
    Borderless, // no frame, covering a whole monitor, taskbar included
    Framed      // the system's frame, resizable, at the size the description asks for
  };

  struct Desc
  {
    std::wstring title;
    Style style = Style::Borderless;
    std::uint32_t widthPixels = 1280; // of a framed window's client area, in the monitor's own pixels
    std::uint32_t heightPixels = 720;
  };

  /// How far the mouse moved: every movement while the mouse is grabbed, otherwise only with the right button held.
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

  /// Whether a key or a mouse button is held, by its virtual-key code. None is held while the window is not focused.
  [[nodiscard]] bool IsKeyDown(std::uint32_t _virtualKey) const noexcept;

  /// The mouse movement gathered since the last call, which this call resets.
  [[nodiscard]] MouseDelta TakeMouseDelta() noexcept;

  /// Take the mouse for the game: the pointer is hidden and kept inside the window, and every movement is
  /// reported as the device sends it, without the desktop's pointer acceleration. The grab is let go while
  /// the window is not focused and taken again when it is.
  void SetMouseGrab(bool _grab) noexcept;

  [[nodiscard]] Style CurrentStyle() const noexcept
  {
    return m_style;
  }

  /// Change between borderless and framed while running. A borderless window covers the monitor it is
  /// mostly on, and a framed one goes back to where it last was.
  void SetStyle(Style _style);

  /// Ask the window to close, as its close button does.
  void Close() noexcept;

private:
  static constexpr std::size_t KEY_COUNT = 256;

  static LRESULT CALLBACK Procedure(HWND _handle, UINT _message, WPARAM _wParam, LPARAM _lParam);
  [[nodiscard]] LRESULT OnMessage(UINT _message, WPARAM _wParam, LPARAM _lParam);
  void ApplyMouseGrab(bool _grab) noexcept;
  void KeepPointerInside() const noexcept;
  void OnRawInput(LPARAM _lParam) noexcept;

  HWND m_handle = nullptr;
  Style m_style = Style::Borderless;
  RECT m_framedBounds{}; // where the framed window is, or was before it went borderless
  std::uint32_t m_widthPixels = 0;
  std::uint32_t m_heightPixels = 0;
  std::array<bool, KEY_COUNT> m_keyDown{};
  MouseDelta m_mouseDelta;
  POINT m_lastMouse{};
  bool m_looking = false;
  bool m_grabWanted = false;
  bool m_grabbed = false;
};

} // namespace Neuron
