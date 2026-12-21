#include "pch.h"

#include "Window.h"

#include <stdexcept>

#pragma comment(lib, "user32.lib")

namespace Neuron
{

namespace
{

constexpr wchar_t CLASS_NAME[] = L"NeuronWindow";
// The window finds its object through a property, which holds a pointer as a pointer.
constexpr wchar_t OWNER_PROPERTY[] = L"NeuronWindowOwner";

// Where a window of a style goes on the desktop, and the style bits that make it one.
struct Placement
{
  DWORD style;
  int xPixels;
  int yPixels;
  int widthPixels;
  int heightPixels;
};

[[nodiscard]] Placement PlacementOf(const Window::Desc& _desc)
{
  if (_desc.style == Window::Style::Borderless)
  {
    // A window without a frame that covers a monitor exactly is what the system treats as full screen:
    // it goes over the taskbar, and the swap chain can hand its frames straight to the display.
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor) == FALSE)
    {
      throw std::runtime_error("The primary monitor could not be measured.");
    }
    const RECT& area = monitor.rcMonitor;
    return {WS_POPUP, area.left, area.top, area.right - area.left, area.bottom - area.top};
  }

  // The size asked for is the client area's, so the frame is added around it.
  RECT bounds{0, 0, static_cast<LONG>(_desc.widthPixels), static_cast<LONG>(_desc.heightPixels)};
  AdjustWindowRectEx(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0);
  return {WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top};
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

  const Placement placement = PlacementOf(_desc);
  m_handle = CreateWindowExW(0, CLASS_NAME, _desc.title.c_str(), placement.style, placement.xPixels, placement.yPixels,
                             placement.widthPixels, placement.heightPixels, nullptr, nullptr, instance, nullptr);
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
    return 0;

  case WM_RBUTTONDOWN:
    m_looking = true;
    m_lastMouse = {SignedLow(_lParam), SignedHigh(_lParam)};
    SetCapture(m_handle);
    return 0;

  case WM_RBUTTONUP:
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
