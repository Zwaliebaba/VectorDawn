#include "pch.h"

#include "Arena.h"
#include "ArenaMesh.h"
#include "Camera.h"
#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "Mesh.h"
#include "Window.h"

#include <algorithm>
#include <chrono>
#include <exception>

namespace
{

// The light of the place, in linear light. Placeholders until the world has a look of its own.
constexpr Neuron::Vec3 SKY_COLOR{0.32f, 0.49f, 0.66f};
constexpr Neuron::Vec3 SUN_COLOR{1.0f, 0.93f, 0.8f};
constexpr Neuron::Vec3 SKY_LIGHT_COLOR{0.2f, 0.27f, 0.36f};
constexpr Neuron::Vec3 GROUND_LIGHT_COLOR{0.1f, 0.09f, 0.08f};
constexpr float FOG_PER_METER = 0.0025f;

constexpr float LOOK_RADIANS_PER_PIXEL = 0.003f;
// A frame that took longer than this, under a debugger or a dragged window, moves the camera as if it had not.
constexpr float LONGEST_FRAME_SECONDS = 0.1f;

constexpr DirectX::XMFLOAT4X4 IDENTITY{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

// One of two opposite keys as -1, 0 or 1.
[[nodiscard]] float Axis(const Neuron::Window& _window, std::uint32_t _positiveKey, std::uint32_t _negativeKey) noexcept
{
  return (_window.IsKeyDown(_positiveKey) ? 1.0f : 0.0f) - (_window.IsKeyDown(_negativeKey) ? 1.0f : 0.0f);
}

// The free camera's controls: W A S D to fly, E and Q to rise and sink, Shift to go fast,
// and the right mouse button held to look around.
[[nodiscard]] Neuron::FreeCameraInput ReadFreeCamera(Neuron::Window& _window) noexcept
{
  const Neuron::Window::MouseDelta mouse = _window.TakeMouseDelta();
  return {.forward = Axis(_window, 'W', 'S'),
          .right = Axis(_window, 'D', 'A'),
          .up = Axis(_window, 'E', 'Q'),
          .yawRadians = static_cast<float>(mouse.xPixels) * LOOK_RADIANS_PER_PIXEL,
          .pitchRadians = static_cast<float>(-mouse.yPixels) * LOOK_RADIANS_PER_PIXEL,
          .fast = _window.IsKeyDown(VK_SHIFT)};
}

void Run()
{
  // The same arena the server computes (ADR-008), turned into triangles.
  const Game::Arena arena = Game::MakeMvpArena();

  Neuron::Window window({.title = L"Vector:Dawn"});
  Neuron::GraphicsDevice graphics(window.Handle(), window.WidthPixels(), window.HeightPixels());
  Neuron::FlatPipeline pipeline(graphics);
  const Neuron::Mesh ground(graphics, Game::MakeGroundVertices(arena.Ground()));
  const Neuron::Mesh cover(graphics, Game::MakeCoverVertices(arena.Cover()));

  // Behind the middle of the chunk and above it, looking over the cover.
  Neuron::Camera camera;
  camera.positionMeters = {0.0f, arena.Ground().HeightMeters(0.0f, -24.0f) + 9.0f, -24.0f};
  camera.pitchRadians = -0.22f;

  Neuron::FlatPipeline::FrameDesc frame;
  frame.towardSun = Neuron::Normalize({0.45f, 0.8f, -0.4f});
  frame.sunColor = SUN_COLOR;
  frame.skyColor = SKY_LIGHT_COLOR;
  frame.groundColor = GROUND_LIGHT_COLOR;
  frame.fogColor = SKY_COLOR;
  frame.fogPerMeter = FOG_PER_METER;

  std::chrono::steady_clock::time_point lastFrame = std::chrono::steady_clock::now();
  bool styleKeyWasDown = false;
  while (window.PumpMessages())
  {
    if (window.IsKeyDown(VK_ESCAPE))
    {
      window.Close();
    }
    // F11 goes between borderless and a framed window, once for each press.
    const bool styleKeyIsDown = window.IsKeyDown(VK_F11);
    if (styleKeyIsDown && !styleKeyWasDown)
    {
      window.SetStyle(window.CurrentStyle() == Neuron::Window::Style::Borderless ? Neuron::Window::Style::Framed
                                                                                 : Neuron::Window::Style::Borderless);
    }
    styleKeyWasDown = styleKeyIsDown;
    if (window.IsMinimized())
    {
      // Nothing to draw into: sleep until the system has something to say.
      WaitMessage();
      lastFrame = std::chrono::steady_clock::now();
      continue;
    }

    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const float seconds = std::min(std::chrono::duration<float>(now - lastFrame).count(), LONGEST_FRAME_SECONDS);
    lastFrame = now;
    Neuron::MoveFreeCamera(camera, ReadFreeCamera(window), seconds);

    graphics.Resize(window.WidthPixels(), window.HeightPixels());
    frame.viewProjection =
      Neuron::ViewProjection(camera, static_cast<float>(graphics.WidthPixels()) / static_cast<float>(graphics.HeightPixels()));
    frame.cameraPositionMeters = camera.positionMeters;

    ID3D12GraphicsCommandList* const commandList = graphics.BeginFrame({.red = SKY_COLOR.x, .green = SKY_COLOR.y, .blue = SKY_COLOR.z});
    pipeline.Begin(commandList, graphics.FrameIndex(), frame);
    pipeline.Draw(commandList, ground, IDENTITY);
    pipeline.Draw(commandList, cover, IDENTITY);
    graphics.EndFrame();
  }
}

} // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int)
{
  try
  {
    Run();
    return 0;
  }
  catch (const std::exception& fault)
  {
    MessageBoxA(nullptr, fault.what(), "Vector:Dawn", MB_OK | MB_ICONERROR);
    return 1;
  }
}
