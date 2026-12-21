#include "pch.h"

#include "GraphicsDevice.h"
#include "Window.h"

#include <exception>

namespace
{

// The sky the frame is cleared to, in linear light.
constexpr Neuron::GraphicsDevice::ClearColor SKY_COLOR{.red = 0.32f, .green = 0.49f, .blue = 0.66f};

} // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int)
{
  try
  {
    Neuron::Window window({.title = L"Vector:Dawn"});
    Neuron::GraphicsDevice graphics(window.Handle(), window.WidthPixels(), window.HeightPixels());

    while (window.PumpMessages())
    {
      if (window.IsKeyDown(VK_ESCAPE))
      {
        window.Close();
      }
      if (window.IsMinimized())
      {
        // Nothing to draw into: sleep until the system has something to say.
        WaitMessage();
        continue;
      }

      graphics.Resize(window.WidthPixels(), window.HeightPixels());
      static_cast<void>(graphics.BeginFrame(SKY_COLOR));
      graphics.EndFrame();
    }
    return 0;
  }
  catch (const std::exception& fault)
  {
    MessageBoxA(nullptr, fault.what(), "Vector:Dawn", MB_OK | MB_ICONERROR);
    return 1;
  }
}
