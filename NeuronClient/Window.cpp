#include "pch.h"

#include "Window.h"

#include <bit>
#include <stdexcept>

#pragma comment(lib, "user32.lib")

namespace Neuron
{

namespace
{

constexpr wchar_t CLASS_NAME[] = L"NeuronWindow";
// The window finds its object through a property, which holds a pointer as a pointer.
constexpr wchar_t OWNER_PROPERTY[] = L"NeuronWindowOwner";

constexpr DWORD FRAMED_STYLE = WS_OVERLAPPEDWINDOW;
// A window without a frame that covers a monitor exactly is what the system treats as full screen:
// it goes over the taskbar, and the swap chain can hand its frames straight to the display.
constexpr DWORD BORDERLESS_STYLE = WS_POPUP;

[[nodiscard]] DWORD StyleBitsOf(Window::Style _style) noexcept
{
  return _style == Window::Style::Borderless ? BORDERLESS_STYLE : FRAMED_STYLE;
}

// The whole area of a monitor, taskbar included.
[[nodiscard]] RECT AreaOf(HMONITOR _monitor)
{
  MONITORINFO monitor{};
  monitor.cbSize = sizeof(monitor);
  if (GetMonitorInfoW(_monitor, &monitor) == FALSE)
  {
    throw std::runtime_error("The monitor could not be measured.");
  }
  return monitor.rcMonitor;
}

// A framed window with a client area of the size asked for, in the middle of an area.
[[nodiscard]] RECT FramedBoundsIn(const RECT& _area, std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  RECT bounds{0, 0, static_cast<LONG>(_widthPixels), static_cast<LONG>(_heightPixels)};
  AdjustWindowRectEx(&bounds, FRAMED_STYLE, FALSE, 0);
  const LONG widthPixels = bounds.right - bounds.left;
  const LONG heightPixels = bounds.bottom - bounds.top;
  const LONG left = _area.left + (_area.right - _area.left - widthPixels) / 2;
  const LONG top = _area.top + (_area.bottom - _area.top - heightPixels) / 2;
  return {left, top, left + widthPixels, top + heightPixels};
}

[[nodiscard]] std::int32_t SignedLow(LPARAM _lParam) noexcept
{
  return static_cast<std::int16_t>(static_cast<std::uint16_t>(static_cast<std::uint64_t>(_lParam) & 0xFFFFU));
}

[[nodiscard]] std::int32_t SignedHigh(LPARAM _lParam) noexcept
{
  return static_cast<std::int16_t>(static_cast<std::uint16_t>((static_cast<std::uint64_t>(_lParam) >> 16U) & 0xFFFFU));
}

} // namespace

Window::Window(const Desc& _desc)
  : m_style(_desc.style)
{
  const HINSTANCE instance = GetModuleHandleW(nullptr);

  WNDCLASSEXW windowClass{};
  windowClass.cbSize = sizeof(windowClass);
  windowClass.style = CS_HREDRAW | CS_VREDRAW;
  windowClass.lpfnWndProc = &Window::Procedure;
  windowClass.hInstance = instance;
  windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  windowClass.lpszClassName = CLASS_NAME;
  if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
  {
    throw std::runtime_error("The window class could not be registered.");
  }

  // The window starts on the primary monitor. The framed bounds are worked out either way, so that a
  // window that starts borderless has somewhere to go when it is given a frame.
  const RECT area = AreaOf(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
  m_framedBounds = FramedBoundsIn(area, _desc.widthPixels, _desc.heightPixels);
  const RECT& bounds = m_style == Style::Borderless ? area : m_framedBounds;
  m_handle = CreateWindowExW(0, CLASS_NAME, _desc.title.c_str(), StyleBitsOf(m_style), bounds.left, bounds.top, bounds.right - bounds.left,
                             bounds.bottom - bounds.top, nullptr, nullptr, instance, nullptr);
  if (m_handle == nullptr)
  {
    throw std::runtime_error("The window could not be created.");
  }
  if (SetPropW(m_handle, OWNER_PROPERTY, this) == FALSE)
  {
    DestroyWindow(m_handle);
    throw std::runtime_error("The window could not be bound to its object.");
  }

  // The messages sent during creation arrived before the property was set, so the size is read here.
  RECT client{};
  GetClientRect(m_handle, &client);
  m_widthPixels = static_cast<std::uint32_t>(client.right - client.left);
  m_heightPixels = static_cast<std::uint32_t>(client.bottom - client.top);

  ShowWindow(m_handle, SW_SHOW);
}

Window::~Window()
{
  if (m_handle != nullptr)
  {
    RemovePropW(m_handle, OWNER_PROPERTY);
    DestroyWindow(m_handle);
  }
}

bool Window::PumpMessages()
{
  MSG message{};
  while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE)
  {
    if (message.message == WM_QUIT)
    {
      return false;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  return true;
}

bool Window::IsKeyDown(std::uint32_t _virtualKey) const noexcept
{
  return _virtualKey < KEY_COUNT && m_keyDown[_virtualKey];
}

Window::MouseDelta Window::TakeMouseDelta() noexcept
{
  const MouseDelta delta = m_mouseDelta;
  m_mouseDelta = {};
  return delta;
}

void Window::SetStyle(Style _style)
{
  if (_style == m_style || m_handle == nullptr)
  {
    return;
  }

  RECT bounds = m_framedBounds;
  if (_style == Style::Borderless)
  {
    // Remember where the frame was, and cover the monitor the window is mostly on.
    GetWindowRect(m_handle, &m_framedBounds);
    bounds = AreaOf(MonitorFromWindow(m_handle, MONITOR_DEFAULTTONEAREST));
  }
  m_style = _style;

  // The new frame only takes effect when the window is told that its frame changed. The size it ends
  // up with arrives as WM_SIZE, like any other.
  SetWindowLongPtrW(m_handle, GWL_STYLE, static_cast<LONG_PTR>(StyleBitsOf(_style) | WS_VISIBLE));
  SetWindowPos(m_handle, nullptr, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
               SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOOWNERZORDER);
}

void Window::SetMouseGrab(bool _grab) noexcept
{
  m_grabWanted = _grab;
  ApplyMouseGrab(_grab && m_handle != nullptr && GetFocus() == m_handle);
}

void Window::ApplyMouseGrab(bool _grab) noexcept
{
  if (m_handle == nullptr || _grab == m_grabbed)
  {
    return;
  }
  m_grabbed = _grab;
  m_mouseDelta = {};

  // The mouse as a device (usage page 1, usage 2), delivered as WM_INPUT for as long as the grab lasts.
  RAWINPUTDEVICE mouse{};
  mouse.usUsagePage = 0x01;
  mouse.usUsage = 0x02;
  mouse.dwFlags = _grab ? 0UL : RIDEV_REMOVE;
  mouse.hwndTarget = _grab ? m_handle : nullptr;
  RegisterRawInputDevices(&mouse, 1, sizeof(mouse));

  // ShowCursor counts its calls, so it is called once for each change and never twice the same way.
  ShowCursor(_grab ? FALSE : TRUE);
  if (_grab)
  {
    if (m_looking)
    {
      ReleaseCapture();
    }
    KeepPointerInside();
  }
  else
  {
    ClipCursor(nullptr);
  }
}

void Window::KeepPointerInside() const noexcept
{
  RECT client{};
  GetClientRect(m_handle, &client);
  POINT topLeft{client.left, client.top};
  POINT bottomRight{client.right, client.bottom};
  ClientToScreen(m_handle, &topLeft);
  ClientToScreen(m_handle, &bottomRight);
  const RECT area{topLeft.x, topLeft.y, bottomRight.x, bottomRight.y};
  ClipCursor(&area);
}

void Window::OnRawInput(LPARAM _lParam) noexcept
{
  RAWINPUT input{};
  UINT size = sizeof(input);
  // The message carries a handle to the data, which is a pointer in an integer's place.
  const UINT copied = GetRawInputData(std::bit_cast<HRAWINPUT>(_lParam), RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER));
  if (copied == static_cast<UINT>(-1) || input.header.dwType != RIM_TYPEMOUSE)
  {
    return;
  }
  // A tablet or a remote desktop reports positions and not movements; those are not a mouse being turned.
  if ((input.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0)
  {
    return;
  }
  m_mouseDelta.xPixels += input.data.mouse.lLastX;
  m_mouseDelta.yPixels += input.data.mouse.lLastY;
}

void Window::Close() noexcept
{
  if (m_handle != nullptr)
  {
    PostMessageW(m_handle, WM_CLOSE, 0, 0);
  }
}

LRESULT CALLBACK Window::Procedure(HWND _handle, UINT _message, WPARAM _wParam, LPARAM _lParam)
{
  auto* const window = static_cast<Window*>(GetPropW(_handle, OWNER_PROPERTY));
  if (window == nullptr)
  {
    return DefWindowProcW(_handle, _message, _wParam, _lParam);
  }
  return window->OnMessage(_message, _wParam, _lParam);
}

LRESULT Window::OnMessage(UINT _message, WPARAM _wParam, LPARAM _lParam)
{
  switch (_message)
  {
  case WM_SIZE:
    // A minimized window reports a client area of zero by zero.
    m_widthPixels = static_cast<std::uint32_t>(_lParam & 0xFFFF);
    m_heightPixels = static_cast<std::uint32_t>((_lParam >> 16) & 0xFFFF);
    if (m_grabbed)
    {
      KeepPointerInside();
    }
    return 0;

  case WM_MOVE:
    if (m_grabbed)
    {
      KeepPointerInside();
    }
    return 0;

  case WM_SETFOCUS:
    ApplyMouseGrab(m_grabWanted);
    return 0;

  case WM_INPUT:
    if (m_grabbed)
    {
      OnRawInput(_lParam);
    }
    break; // the default handling releases the data

  case WM_LBUTTONDOWN:
    m_keyDown[VK_LBUTTON] = true;
    return 0;

  case WM_LBUTTONUP:
    m_keyDown[VK_LBUTTON] = false;
    return 0;

  case WM_KEYDOWN:
  case WM_SYSKEYDOWN:
    if (_wParam < KEY_COUNT)
    {
      m_keyDown[_wParam] = true;
    }
    break; // the default handling keeps Alt+F4 and the system menu working

  case WM_KEYUP:
  case WM_SYSKEYUP:
    if (_wParam < KEY_COUNT)
    {
      m_keyDown[_wParam] = false;
    }
    break;

  case WM_KILLFOCUS:
    // A key released while another window has the focus never reports its release here.
    m_keyDown.fill(false);
    if (m_looking)
    {
      ReleaseCapture();
    }
    ApplyMouseGrab(false);
    return 0;

  case WM_RBUTTONDOWN:
    m_keyDown[VK_RBUTTON] = true;
    if (m_grabbed)
    {
      return 0;
    }
    m_looking = true;
    m_lastMouse = {SignedLow(_lParam), SignedHigh(_lParam)};
    SetCapture(m_handle);
    return 0;

  case WM_RBUTTONUP:
    m_keyDown[VK_RBUTTON] = false;
    if (m_looking)
    {
      ReleaseCapture();
    }
    return 0;

  case WM_CAPTURECHANGED:
    m_looking = false;
    return 0;

  case WM_MOUSEMOVE:
    if (m_looking)
    {
      const POINT now{SignedLow(_lParam), SignedHigh(_lParam)};
      m_mouseDelta.xPixels += now.x - m_lastMouse.x;
      m_mouseDelta.yPixels += now.y - m_lastMouse.y;
      m_lastMouse = now;
    }
    return 0;

  case WM_DESTROY:
    RemovePropW(m_handle, OWNER_PROPERTY);
    m_handle = nullptr;
    PostQuitMessage(0);
    return 0;

  default:
    break;
  }
  return DefWindowProcW(m_handle, _message, _wParam, _lParam);
}

} // namespace Neuron
