#pragma once

#include "DdsImage.h"
#include "WindowsHeaders.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace Neuron
{

/// The Direct3D 12 device, the swap chain of one window, and the frame that is being drawn (ADR-012).
/// One thread uses it. A frame is BeginFrame, the maps the picture reads, BeginPicture, the draws, EndFrame.
class GraphicsDevice
{
public:
  /// Frames the CPU may record while the GPU is still drawing an earlier one. It is also the number of back buffers.
  static constexpr std::uint32_t FRAME_COUNT = 2;
  /// What a pipeline state names as its render target and depth formats. Shading is linear and the
  /// render target view encodes sRGB on write.
  static constexpr DXGI_FORMAT RENDER_TARGET_FORMAT = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
  static constexpr DXGI_FORMAT DEPTH_FORMAT = DXGI_FORMAT_D32_FLOAT;

  /// A color in linear light.
  struct ClearColor
  {
    float red = 0.0f;
    float green = 0.0f;
    float blue = 0.0f;
  };

  GraphicsDevice(HWND _window, std::uint32_t _widthPixels, std::uint32_t _heightPixels);
  ~GraphicsDevice();

  GraphicsDevice(const GraphicsDevice&) = delete;
  GraphicsDevice& operator=(const GraphicsDevice&) = delete;
  GraphicsDevice(GraphicsDevice&&) = delete;
  GraphicsDevice& operator=(GraphicsDevice&&) = delete;

  [[nodiscard]] ID3D12Device* Device() const noexcept
  {
    return m_device.Get();
  }
  [[nodiscard]] std::uint32_t WidthPixels() const noexcept
  {
    return m_widthPixels;
  }
  [[nodiscard]] std::uint32_t HeightPixels() const noexcept
  {
    return m_heightPixels;
  }
  /// Which of the FRAME_COUNT frames is being recorded. Per-frame data that the GPU reads is indexed by it.
  [[nodiscard]] std::uint32_t FrameIndex() const noexcept
  {
    return m_frameIndex;
  }

  /// Follow the window to a new client size. Neither size may be zero.
  void Resize(std::uint32_t _widthPixels, std::uint32_t _heightPixels);

  /// Start a frame. The command list is the one to record on until EndFrame: first what is drawn into
  /// targets of its own and read by the picture, and after BeginPicture the picture itself.
  [[nodiscard]] ID3D12GraphicsCommandList* BeginFrame();

  /// Start the picture: the back buffer and the depth buffer are bound and cleared, and the viewport covers
  /// them. The picture is one stretch from here to EndFrame, because a GPU that draws in tiles pays for
  /// every change of target.
  void BeginPicture(const ClearColor& _clearColor);

  /// Submit the frame and present it at the next vertical blank.
  void EndFrame();

  /// How long the GPU was at work on one frame: before BeginPicture, and on the picture.
  struct GpuTime
  {
    std::chrono::nanoseconds beforePicture{0};
    std::chrono::nanoseconds picture{0};
  };

  /// The time of the last frame the GPU has finished, once: nothing until there is another one.
  [[nodiscard]] std::optional<GpuTime> TakeGpuTime() noexcept;

  /// A buffer on the GPU holding a copy of `_bytes`, for data that does not change: a mesh's vertices.
  /// Not to be called between BeginFrame and EndFrame.
  [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateStaticBuffer(std::span<const std::byte> _bytes);

  /// A texture on the GPU with one layer for each of `_layers`, in their order, for a pixel shader to
  /// sample. The images must have one shape (`SameShape`) and there must be at least one; anything else
  /// throws. Not to be called between BeginFrame and EndFrame.
  [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateStaticTextureArray(std::span<const DdsImage> _layers);

  /// The DXGI format that stores texels as `_format` does.
  [[nodiscard]] static constexpr DXGI_FORMAT FormatOf(TextureFormat _format) noexcept
  {
    switch (_format)
    {
    case TextureFormat::Bc4Unorm:
      return DXGI_FORMAT_BC4_UNORM;
    }
    return DXGI_FORMAT_UNKNOWN;
  }

  /// Block until the GPU has finished everything submitted so far.
  void WaitForGpu();

private:
  struct HandleCloser
  {
    void operator()(HANDLE _handle) const noexcept;
  };

  void CreateDevice();
  void CreateSwapChain(HWND _window);
  void CreateTargets();
  void CreateTimestamps();
  void MarkTime(std::uint32_t _mark) noexcept;
  void ReadTimestamps();
  [[nodiscard]] bool TryWaitForGpu() noexcept;
  [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE BackBufferView() const noexcept;

  Microsoft::WRL::ComPtr<IDXGIFactory6> m_factory;
  Microsoft::WRL::ComPtr<ID3D12Device> m_device;
  Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_queue;
  Microsoft::WRL::ComPtr<IDXGISwapChain3> m_swapChain;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_renderTargetHeap;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_depthHeap;
  std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, FRAME_COUNT> m_backBuffers;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_depthBuffer;
  std::array<Microsoft::WRL::ComPtr<ID3D12CommandAllocator>, FRAME_COUNT> m_allocators;
  Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> m_commandList;
  Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;
  std::unique_ptr<void, HandleCloser> m_fenceEvent;
  std::array<std::uint64_t, FRAME_COUNT> m_fenceValues{};
  // A frame leaves its marks in its own slot, and they are read when the GPU has let go of that slot.
  Microsoft::WRL::ComPtr<ID3D12QueryHeap> m_timestamps;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_timestampReadback;
  std::array<bool, FRAME_COUNT> m_isTimed{};
  std::uint64_t m_timestampsPerSecond = 0;
  std::optional<GpuTime> m_gpuTime;
  std::uint32_t m_renderTargetViewBytes = 0;
  std::uint32_t m_frameIndex = 0;
  std::uint32_t m_widthPixels = 0;
  std::uint32_t m_heightPixels = 0;
};

} // namespace Neuron
