#include "pch.h"

#include "GraphicsDevice.h"

#include "GraphicsFault.h"

#include <d3d12sdklayers.h>

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

constexpr DXGI_FORMAT BACK_BUFFER_FORMAT = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr D3D_FEATURE_LEVEL FEATURE_LEVEL = D3D_FEATURE_LEVEL_12_0;
// What NeuronClient.vcxproj compiles every shader to (ADR-044).
constexpr D3D_SHADER_MODEL SHADER_MODEL = D3D_SHADER_MODEL_6_7;
constexpr const char* SHADER_MODEL_MISSING =
  "This PC's graphics do not support shader model 6.7, which Vector:Dawn needs. Update Windows and the graphics driver, and try again.";
// Depth is reversed (ADR-040): nothing is farther than zero.
constexpr float FAR_DEPTH = 0.0f;

// The marks a frame leaves on the GPU's clock.
constexpr std::uint32_t FRAME_BEGAN = 0;
constexpr std::uint32_t PICTURE_BEGAN = 1;
constexpr std::uint32_t PICTURE_ENDED = 2;
constexpr std::uint32_t FRAME_ENDED = 3;
constexpr std::uint32_t MARKS_PER_FRAME = 4;

// The picture's place among the render target views, after the back buffers'.
constexpr std::uint32_t PICTURE_VIEW = GraphicsDevice::FRAME_COUNT;
// Black, and no part of it a light's own color. The sky covers it.
constexpr float EMPTY_PICTURE[4] = {0.0f, 0.0f, 0.0f, 0.0f};

[[nodiscard]] D3D12_HEAP_PROPERTIES HeapOf(D3D12_HEAP_TYPE _type) noexcept
{
  return {.Type = _type,
          .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
          .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
          .CreationNodeMask = 1,
          .VisibleNodeMask = 1};
}

[[nodiscard]] D3D12_RESOURCE_DESC BufferOf(std::uint64_t _bytes) noexcept
{
  return {.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
          .Alignment = 0,
          .Width = _bytes,
          .Height = 1,
          .DepthOrArraySize = 1,
          .MipLevels = 1,
          .Format = DXGI_FORMAT_UNKNOWN,
          .SampleDesc = {.Count = 1, .Quality = 0},
          .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
          .Flags = D3D12_RESOURCE_FLAG_NONE};
}

[[nodiscard]] D3D12_RESOURCE_BARRIER TransitionOf(ID3D12Resource* _resource, D3D12_RESOURCE_STATES _before,
                                                  D3D12_RESOURCE_STATES _after) noexcept
{
  D3D12_RESOURCE_BARRIER barrier{};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
  barrier.Transition.pResource = _resource;
  barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  barrier.Transition.StateBefore = _before;
  barrier.Transition.StateAfter = _after;
  return barrier;
}

[[nodiscard]] bool RunsOurShaders(ID3D12Device* _device) noexcept
{
  // The call fails when Windows itself is too old to know the model, and lowers the value when the driver is.
  D3D12_FEATURE_DATA_SHADER_MODEL highest{.HighestShaderModel = SHADER_MODEL};
  return SUCCEEDED(_device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &highest, sizeof(highest))) &&
         highest.HighestShaderModel >= SHADER_MODEL;
}

} // namespace

void GraphicsDevice::HandleCloser::operator()(HANDLE _handle) const noexcept
{
  CloseHandle(_handle);
}

GraphicsDevice::GraphicsDevice(HWND _window, std::uint32_t _widthPixels, std::uint32_t _heightPixels)
  : m_widthPixels(_widthPixels),
    m_heightPixels(_heightPixels)
{
  CreateDevice();

  const D3D12_COMMAND_QUEUE_DESC queueDesc{.Type = D3D12_COMMAND_LIST_TYPE_DIRECT,
                                           .Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL,
                                           .Flags = D3D12_COMMAND_QUEUE_FLAG_NONE,
                                           .NodeMask = 0};
  RequireSuccess(m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_queue)), "The command queue could not be created.");

  CreateSwapChain(_window);

  const D3D12_DESCRIPTOR_HEAP_DESC renderTargetHeapDesc{
    .Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV, .NumDescriptors = FRAME_COUNT + 1, .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE, .NodeMask = 0};
  RequireSuccess(m_device->CreateDescriptorHeap(&renderTargetHeapDesc, IID_PPV_ARGS(&m_renderTargetHeap)),
                 "The render target descriptor heap could not be created.");
  m_renderTargetViewBytes = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

  const D3D12_DESCRIPTOR_HEAP_DESC depthHeapDesc{
    .Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV, .NumDescriptors = 1, .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE, .NodeMask = 0};
  RequireSuccess(m_device->CreateDescriptorHeap(&depthHeapDesc, IID_PPV_ARGS(&m_depthHeap)),
                 "The depth descriptor heap could not be created.");

  for (ComPtr<ID3D12CommandAllocator>& allocator : m_allocators)
  {
    RequireSuccess(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)),
                   "A command allocator could not be created.");
  }
  RequireSuccess(
    m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_allocators[m_frameIndex].Get(), nullptr, IID_PPV_ARGS(&m_commandList)),
    "The command list could not be created.");
  // A command list is created open, and every use of this one starts with a Reset.
  RequireSuccess(m_commandList->Close(), "The command list could not be closed.");

  RequireSuccess(m_device->CreateFence(m_fenceValues[m_frameIndex], D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)),
                 "The fence could not be created.");
  ++m_fenceValues[m_frameIndex];
  m_fenceEvent.reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
  if (m_fenceEvent == nullptr)
  {
    throw GraphicsFault("The fence event could not be created.", HRESULT_FROM_WIN32(GetLastError()));
  }

  CreateTargets();
  CreateTimestamps();
}

GraphicsDevice::~GraphicsDevice()
{
  // The GPU may still be reading what the members below are about to release. If the wait fails the
  // device is already lost, and there is nothing left to protect.
  if (m_queue != nullptr && m_fence != nullptr && m_fenceEvent != nullptr)
  {
    static_cast<void>(TryWaitForGpu());
  }
}

void GraphicsDevice::CreateDevice()
{
  UINT factoryFlags = 0;
#if defined(_DEBUG)
  // The debug layer is an optional Windows feature (Graphics Tools). Without it the build still runs.
  ComPtr<ID3D12Debug> debug;
  if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))
  {
    debug->EnableDebugLayer();
    factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
  }
#endif
  RequireSuccess(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_factory)), "The DXGI factory could not be created.");

  // The fastest hardware adapter that runs Direct3D 12 and our shaders, as the system orders them.
  ComPtr<IDXGIAdapter1> adapter;
  bool shaderModelMissing = false;
  for (UINT index = 0;
       m_factory->EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)) != DXGI_ERROR_NOT_FOUND;
       ++index)
  {
    DXGI_ADAPTER_DESC1 adapterDesc{};
    if (SUCCEEDED(adapter->GetDesc1(&adapterDesc)) && (adapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
        SUCCEEDED(D3D12CreateDevice(adapter.Get(), FEATURE_LEVEL, IID_PPV_ARGS(&m_device))))
    {
      if (RunsOurShaders(m_device.Get()))
      {
        m_adapter = adapter;
        return;
      }
      m_device.Reset();
      shaderModelMissing = true;
    }
  }
  // A graphics card that lacks only the shader model is a driver to update, not a reason to draw slowly without a word.
  if (shaderModelMissing)
  {
    throw GraphicsFault(SHADER_MODEL_MISSING, DXGI_ERROR_UNSUPPORTED);
  }

  // No hardware adapter: the software rasterizer draws the same picture, slowly. It keeps a virtual machine usable.
  RequireSuccess(m_factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)), "No Direct3D 12 adapter was found.");
  RequireSuccess(D3D12CreateDevice(adapter.Get(), FEATURE_LEVEL, IID_PPV_ARGS(&m_device)), "The Direct3D 12 device could not be created.");
  if (!RunsOurShaders(m_device.Get()))
  {
    throw GraphicsFault(SHADER_MODEL_MISSING, DXGI_ERROR_UNSUPPORTED);
  }
  m_adapter = adapter;
}

std::string GraphicsDevice::AdapterName() const
{
  DXGI_ADAPTER_DESC1 adapterDesc{};
  if (FAILED(m_adapter->GetDesc1(&adapterDesc)))
  {
    return "unknown";
  }
  // The report is plain text, so a letter outside ASCII is written as a question mark.
  std::string name;
  for (const wchar_t letter : adapterDesc.Description)
  {
    if (letter == L'\0')
    {
      break;
    }
    name.push_back(letter >= L' ' && letter <= L'~' ? static_cast<char>(letter) : '?');
  }
  return name;
}

GraphicsDevice::VideoMemory GraphicsDevice::VideoMemoryNow() const noexcept
{
  ComPtr<IDXGIAdapter3> adapter;
  DXGI_QUERY_VIDEO_MEMORY_INFO info{};
  if (FAILED(m_adapter.As(&adapter)) || FAILED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)))
  {
    return {};
  }
  return {.usedBytes = info.CurrentUsage, .budgetBytes = info.Budget};
}

void GraphicsDevice::CreateSwapChain(HWND _window)
{
  const DXGI_SWAP_CHAIN_DESC1 swapChainDesc{.Width = m_widthPixels,
                                            .Height = m_heightPixels,
                                            .Format = BACK_BUFFER_FORMAT,
                                            .Stereo = FALSE,
                                            .SampleDesc = {.Count = 1, .Quality = 0},
                                            .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
                                            .BufferCount = FRAME_COUNT,
                                            .Scaling = DXGI_SCALING_STRETCH,
                                            .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD,
                                            .AlphaMode = DXGI_ALPHA_MODE_IGNORE,
                                            .Flags = 0};
  ComPtr<IDXGISwapChain1> swapChain;
  RequireSuccess(m_factory->CreateSwapChainForHwnd(m_queue.Get(), _window, &swapChainDesc, nullptr, nullptr, &swapChain),
                 "The swap chain could not be created.");
  RequireSuccess(swapChain.As(&m_swapChain), "The swap chain does not support the interface the renderer needs.");
  // Alt+Enter would switch to exclusive full screen, which ADR-012 leaves out.
  RequireSuccess(m_factory->MakeWindowAssociation(_window, DXGI_MWA_NO_ALT_ENTER), "The window could not be associated.");
  m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
}

void GraphicsDevice::CreateTargets()
{
  D3D12_RENDER_TARGET_VIEW_DESC renderTargetViewDesc{};
  renderTargetViewDesc.Format = RENDER_TARGET_FORMAT;
  renderTargetViewDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
  for (std::uint32_t index = 0; index < FRAME_COUNT; ++index)
  {
    RequireSuccess(m_swapChain->GetBuffer(index, IID_PPV_ARGS(&m_backBuffers[index])), "A back buffer could not be reached.");
    m_device->CreateRenderTargetView(m_backBuffers[index].Get(), &renderTargetViewDesc, RenderTargetView(index));
  }

  const D3D12_HEAP_PROPERTIES heap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
  D3D12_RESOURCE_DESC pictureDesc{.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
                                  .Alignment = 0,
                                  .Width = m_widthPixels,
                                  .Height = m_heightPixels,
                                  .DepthOrArraySize = 1,
                                  .MipLevels = 1,
                                  .Format = RENDER_TARGET_FORMAT,
                                  .SampleDesc = PICTURE_SAMPLING,
                                  .Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
                                  .Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET};
  D3D12_CLEAR_VALUE pictureClear{};
  pictureClear.Format = RENDER_TARGET_FORMAT;
  std::ranges::copy(EMPTY_PICTURE, pictureClear.Color);
  RequireSuccess(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &pictureDesc, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                                   &pictureClear, IID_PPV_ARGS(&m_pictureSamples)),
                 "The samples of the picture could not be created.");
  renderTargetViewDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMS;
  m_device->CreateRenderTargetView(m_pictureSamples.Get(), &renderTargetViewDesc, RenderTargetView(PICTURE_VIEW));
  pictureDesc.SampleDesc = {.Count = 1, .Quality = 0};
  RequireSuccess(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &pictureDesc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                                   &pictureClear, IID_PPV_ARGS(&m_picture)),
                 "The picture could not be created.");

  const D3D12_RESOURCE_DESC depthDesc{.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
                                      .Alignment = 0,
                                      .Width = m_widthPixels,
                                      .Height = m_heightPixels,
                                      .DepthOrArraySize = 1,
                                      .MipLevels = 1,
                                      .Format = DEPTH_FORMAT,
                                      .SampleDesc = PICTURE_SAMPLING,
                                      .Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
                                      .Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL};
  D3D12_CLEAR_VALUE depthClear{};
  depthClear.Format = DEPTH_FORMAT;
  depthClear.DepthStencil.Depth = FAR_DEPTH;
  RequireSuccess(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &depthDesc, D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear,
                                                   IID_PPV_ARGS(&m_depthBuffer)),
                 "The depth buffer could not be created.");
  m_device->CreateDepthStencilView(m_depthBuffer.Get(), nullptr, m_depthHeap->GetCPUDescriptorHandleForHeapStart());
}

void GraphicsDevice::Resize(std::uint32_t _widthPixels, std::uint32_t _heightPixels)
{
  if (_widthPixels == m_widthPixels && _heightPixels == m_heightPixels)
  {
    return;
  }

  // The swap chain cannot resize buffers that anything still refers to, the GPU included.
  WaitForGpu();
  for (ComPtr<ID3D12Resource>& backBuffer : m_backBuffers)
  {
    backBuffer.Reset();
  }
  m_pictureSamples.Reset();
  m_picture.Reset();
  m_depthBuffer.Reset();
  m_fenceValues.fill(m_fenceValues[m_frameIndex]);

  RequireSuccess(m_swapChain->ResizeBuffers(FRAME_COUNT, _widthPixels, _heightPixels, BACK_BUFFER_FORMAT, 0),
                 "The swap chain could not be resized.");
  m_widthPixels = _widthPixels;
  m_heightPixels = _heightPixels;
  m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
  CreateTargets();
}

ID3D12GraphicsCommandList* GraphicsDevice::BeginFrame()
{
  ID3D12CommandAllocator* const allocator = m_allocators[m_frameIndex].Get();
  RequireSuccess(allocator->Reset(), "The command allocator could not be reset.");
  RequireSuccess(m_commandList->Reset(allocator, nullptr), "The command list could not be reset.");
  MarkTime(FRAME_BEGAN);
  return m_commandList.Get();
}

void GraphicsDevice::BeginPicture()
{
  MarkTime(PICTURE_BEGAN);
  const D3D12_CPU_DESCRIPTOR_HANDLE pictureView = RenderTargetView(PICTURE_VIEW);
  const D3D12_CPU_DESCRIPTOR_HANDLE depthView = m_depthHeap->GetCPUDescriptorHandleForHeapStart();
  Cover(pictureView, &depthView);
  m_commandList->ClearRenderTargetView(pictureView, EMPTY_PICTURE, 0, nullptr);
  m_commandList->ClearDepthStencilView(depthView, D3D12_CLEAR_FLAG_DEPTH, FAR_DEPTH, 0, 0, nullptr);
}

void GraphicsDevice::EndPicture()
{
  // This frame's depth has done its work. A GPU that draws in tiles need not write it out.
  m_commandList->DiscardResource(m_depthBuffer.Get(), nullptr);
  const std::array toResolve{TransitionOf(m_pictureSamples.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE),
                             TransitionOf(m_picture.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RESOLVE_DEST)};
  m_commandList->ResourceBarrier(static_cast<UINT>(toResolve.size()), toResolve.data());
  // The mean of the samples is taken in linear light, because the format says that they are sRGB.
  m_commandList->ResolveSubresource(m_picture.Get(), 0, m_pictureSamples.Get(), 0, RENDER_TARGET_FORMAT);
  const std::array toRead{TransitionOf(m_pictureSamples.Get(), D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET),
                          TransitionOf(m_picture.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
  m_commandList->ResourceBarrier(static_cast<UINT>(toRead.size()), toRead.data());
  m_commandList->DiscardResource(m_pictureSamples.Get(), nullptr);
  MarkTime(PICTURE_ENDED);
}

void GraphicsDevice::BeginScreen()
{
  const D3D12_RESOURCE_BARRIER toRenderTarget =
    TransitionOf(m_backBuffers[m_frameIndex].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
  m_commandList->ResourceBarrier(1, &toRenderTarget);
  Cover(RenderTargetView(m_frameIndex), nullptr);
  // What an earlier frame left on the screen is not needed again.
  m_commandList->DiscardResource(m_backBuffers[m_frameIndex].Get(), nullptr);
}

void GraphicsDevice::Cover(const D3D12_CPU_DESCRIPTOR_HANDLE& _target, const D3D12_CPU_DESCRIPTOR_HANDLE* _depth)
{
  m_commandList->OMSetRenderTargets(1, &_target, FALSE, _depth);
  const D3D12_VIEWPORT viewport{.TopLeftX = 0.0f,
                                .TopLeftY = 0.0f,
                                .Width = static_cast<float>(m_widthPixels),
                                .Height = static_cast<float>(m_heightPixels),
                                .MinDepth = 0.0f,
                                .MaxDepth = 1.0f};
  const D3D12_RECT scissor{0, 0, static_cast<LONG>(m_widthPixels), static_cast<LONG>(m_heightPixels)};
  m_commandList->RSSetViewports(1, &viewport);
  m_commandList->RSSetScissorRects(1, &scissor);
}

void GraphicsDevice::EndFrame()
{
  const D3D12_RESOURCE_BARRIER toPresent =
    TransitionOf(m_backBuffers[m_frameIndex].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
  m_commandList->ResourceBarrier(1, &toPresent);
  MarkTime(FRAME_ENDED);
  const UINT firstMark = MARKS_PER_FRAME * m_frameIndex;
  m_commandList->ResolveQueryData(m_timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, firstMark, MARKS_PER_FRAME, m_timestampReadback.Get(),
                                  sizeof(std::uint64_t) * firstMark);
  m_isTimed[m_frameIndex] = true;
  RequireSuccess(m_commandList->Close(), "The command list could not be closed.");

  ID3D12CommandList* const lists[] = {m_commandList.Get()};
  m_queue->ExecuteCommandLists(1, lists);

  // An interval of one waits for the vertical blank. A removed device is reported here first.
  RequireSuccess(m_swapChain->Present(1, 0), "The frame could not be presented.");

  // Mark the end of this frame on the queue, and do not record over the next one until the GPU has let go of it.
  const std::uint64_t submitted = m_fenceValues[m_frameIndex];
  RequireSuccess(m_queue->Signal(m_fence.Get(), submitted), "The frame could not be marked on the queue.");
  m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
  if (m_fence->GetCompletedValue() < m_fenceValues[m_frameIndex])
  {
    RequireSuccess(m_fence->SetEventOnCompletion(m_fenceValues[m_frameIndex], m_fenceEvent.get()), "The frame could not be waited for.");
    WaitForSingleObject(m_fenceEvent.get(), INFINITE);
  }
  m_fenceValues[m_frameIndex] = submitted + 1;
  ReadTimestamps();
}

std::optional<GraphicsDevice::GpuTime> GraphicsDevice::TakeGpuTime() noexcept
{
  return std::exchange(m_gpuTime, std::nullopt);
}

void GraphicsDevice::CreateTimestamps()
{
  const D3D12_QUERY_HEAP_DESC heapDesc{.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP, .Count = MARKS_PER_FRAME * FRAME_COUNT, .NodeMask = 0};
  RequireSuccess(m_device->CreateQueryHeap(&heapDesc, IID_PPV_ARGS(&m_timestamps)), "The timestamp heap could not be created.");
  const D3D12_HEAP_PROPERTIES heap = HeapOf(D3D12_HEAP_TYPE_READBACK);
  const D3D12_RESOURCE_DESC bufferDesc = BufferOf(sizeof(std::uint64_t) * heapDesc.Count);
  RequireSuccess(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&m_timestampReadback)),
                 "The timestamp buffer could not be created.");
  RequireSuccess(m_queue->GetTimestampFrequency(&m_timestampsPerSecond), "The GPU's clock could not be read.");
}

void GraphicsDevice::MarkTime(std::uint32_t _mark) noexcept
{
  m_commandList->EndQuery(m_timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, MARKS_PER_FRAME * m_frameIndex + _mark);
}

void GraphicsDevice::ReadTimestamps()
{
  // The slot of the frame that is recorded next holds the marks of an earlier one, which the GPU has finished.
  if (!m_isTimed[m_frameIndex])
  {
    return;
  }
  m_isTimed[m_frameIndex] = false;
  std::array<std::uint64_t, MARKS_PER_FRAME> marks{};
  const std::size_t firstByte = sizeof(marks) * m_frameIndex;
  const D3D12_RANGE read{.Begin = firstByte, .End = firstByte + sizeof(marks)};
  void* mapped = nullptr;
  RequireSuccess(m_timestampReadback->Map(0, &read, &mapped), "The timestamp buffer could not be mapped.");
  std::memcpy(marks.data(), static_cast<const std::byte*>(mapped) + firstByte, sizeof(marks));
  const D3D12_RANGE nothingWritten{.Begin = 0, .End = 0};
  m_timestampReadback->Unmap(0, &nothingWritten);

  // A clock that was reset between two marks, as when the GPU sleeps, tells nothing.
  if (m_timestampsPerSecond == 0 || !std::ranges::is_sorted(marks))
  {
    return;
  }
  const auto lasted = [this](std::uint64_t _ticks)
  {
    const std::chrono::duration<double> seconds(static_cast<double>(_ticks) / static_cast<double>(m_timestampsPerSecond));
    return std::chrono::duration_cast<std::chrono::nanoseconds>(seconds);
  };
  m_gpuTime = GpuTime{.beforePicture = lasted(marks[PICTURE_BEGAN] - marks[FRAME_BEGAN]),
                      .picture = lasted(marks[PICTURE_ENDED] - marks[PICTURE_BEGAN]),
                      .afterPicture = lasted(marks[FRAME_ENDED] - marks[PICTURE_ENDED])};
}

ComPtr<ID3D12Resource> GraphicsDevice::CreateStaticBuffer(std::span<const std::byte> _bytes)
{
  const D3D12_RESOURCE_DESC bufferDesc = BufferOf(_bytes.size());

  // The bytes go into a buffer the CPU can write, and the GPU copies them into one that only it reads.
  const D3D12_HEAP_PROPERTIES uploadHeap = HeapOf(D3D12_HEAP_TYPE_UPLOAD);
  ComPtr<ID3D12Resource> staging;
  RequireSuccess(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                   nullptr, IID_PPV_ARGS(&staging)),
                 "A staging buffer could not be created.");
  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(staging->Map(0, &nothingRead, &mapped), "A staging buffer could not be mapped.");
  std::memcpy(mapped, _bytes.data(), _bytes.size());
  staging->Unmap(0, nullptr);

  // A buffer starts in the common state, is promoted by the copy, and decays again when the list has run.
  // The same holds when it is later read as a vertex buffer, so it needs no barrier at all.
  const D3D12_HEAP_PROPERTIES defaultHeap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
  ComPtr<ID3D12Resource> buffer;
  RequireSuccess(m_device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                   IID_PPV_ARGS(&buffer)),
                 "A static buffer could not be created.");

  ID3D12CommandAllocator* const allocator = m_allocators[m_frameIndex].Get();
  RequireSuccess(allocator->Reset(), "The command allocator could not be reset.");
  RequireSuccess(m_commandList->Reset(allocator, nullptr), "The command list could not be reset.");
  m_commandList->CopyBufferRegion(buffer.Get(), 0, staging.Get(), 0, _bytes.size());
  RequireSuccess(m_commandList->Close(), "The command list could not be closed.");
  ID3D12CommandList* const lists[] = {m_commandList.Get()};
  m_queue->ExecuteCommandLists(1, lists);

  // The staging buffer must outlive the copy, so the copy is waited for before it goes out of scope.
  WaitForGpu();
  return buffer;
}

ComPtr<ID3D12Resource> GraphicsDevice::CreateStaticTextureArray(std::span<const DdsImage> _layers)
{
  if (_layers.empty() || !SameShape(_layers) || _layers.size() > MAX_TEXTURE_LAYERS)
  {
    throw GraphicsFault("The layers of a texture do not have one shape.", E_INVALIDARG);
  }
  const DdsImage& first = _layers.front();
  const D3D12_RESOURCE_DESC textureDesc{.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
                                        .Alignment = 0,
                                        .Width = first.widthTexels,
                                        .Height = first.heightTexels,
                                        .DepthOrArraySize = static_cast<UINT16>(_layers.size()),
                                        .MipLevels = static_cast<UINT16>(first.mipCount),
                                        .Format = FormatOf(first.format),
                                        .SampleDesc = {.Count = 1, .Quality = 0},
                                        .Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
                                        .Flags = D3D12_RESOURCE_FLAG_NONE};

  // Where the device wants each mip of each layer in a buffer it can copy from, and how its rows are spaced
  // there. For a block format a row is a row of blocks.
  const UINT pieceCount = static_cast<UINT>(_layers.size()) * first.mipCount;
  std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(pieceCount);
  std::vector<UINT> rowCounts(pieceCount);
  std::vector<UINT64> rowBytes(pieceCount);
  UINT64 stagingBytes = 0;
  m_device->GetCopyableFootprints(&textureDesc, 0, pieceCount, 0, footprints.data(), rowCounts.data(), rowBytes.data(), &stagingBytes);

  const D3D12_RESOURCE_DESC stagingDesc = BufferOf(stagingBytes);
  const D3D12_HEAP_PROPERTIES uploadHeap = HeapOf(D3D12_HEAP_TYPE_UPLOAD);
  ComPtr<ID3D12Resource> staging;
  RequireSuccess(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &stagingDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                   nullptr, IID_PPV_ARGS(&staging)),
                 "A staging buffer could not be created.");
  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(staging->Map(0, &nothingRead, &mapped), "A staging buffer could not be mapped.");
  bool fits = true;
  for (UINT piece = 0; piece < pieceCount; ++piece)
  {
    // A piece is numbered mip first, then layer, as Direct3D numbers subresources.
    const std::span<const std::byte> mip = MipOf(_layers[piece / first.mipCount], piece % first.mipCount);
    if (mip.size() != rowBytes[piece] * rowCounts[piece])
    {
      fits = false;
      break;
    }
    for (UINT row = 0; row < rowCounts[piece]; ++row)
    {
      std::memcpy(static_cast<std::byte*>(mapped) + footprints[piece].Offset +
                    static_cast<UINT64>(row) * footprints[piece].Footprint.RowPitch,
                  mip.data() + static_cast<std::size_t>(row * rowBytes[piece]), static_cast<std::size_t>(rowBytes[piece]));
    }
  }
  staging->Unmap(0, nullptr);
  if (!fits)
  {
    throw GraphicsFault("A texture's bytes are not the size the device expects.", E_INVALIDARG);
  }

  // A texture does not decay to the common state as a buffer does, so its states are spelled out: made
  // to be copied into, and handed to the pixel shader when the copies are done.
  const D3D12_HEAP_PROPERTIES defaultHeap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
  ComPtr<ID3D12Resource> texture;
  RequireSuccess(m_device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc, D3D12_RESOURCE_STATE_COPY_DEST,
                                                   nullptr, IID_PPV_ARGS(&texture)),
                 "A static texture could not be created.");

  ID3D12CommandAllocator* const allocator = m_allocators[m_frameIndex].Get();
  RequireSuccess(allocator->Reset(), "The command allocator could not be reset.");
  RequireSuccess(m_commandList->Reset(allocator, nullptr), "The command list could not be reset.");
  for (UINT piece = 0; piece < pieceCount; ++piece)
  {
    D3D12_TEXTURE_COPY_LOCATION from{};
    from.pResource = staging.Get();
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint = footprints[piece];
    D3D12_TEXTURE_COPY_LOCATION to{};
    to.pResource = texture.Get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.SubresourceIndex = piece;
    m_commandList->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
  }
  D3D12_RESOURCE_BARRIER readable{};
  readable.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  readable.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
  readable.Transition.pResource = texture.Get();
  readable.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  readable.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
  readable.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
  m_commandList->ResourceBarrier(1, &readable);
  RequireSuccess(m_commandList->Close(), "The command list could not be closed.");
  ID3D12CommandList* const lists[] = {m_commandList.Get()};
  m_queue->ExecuteCommandLists(1, lists);

  // The staging buffer must outlive the copies, so they are waited for before it goes out of scope.
  WaitForGpu();
  return texture;
}

void GraphicsDevice::WaitForGpu()
{
  if (!TryWaitForGpu())
  {
    throw GraphicsFault("The GPU could not be waited for.", m_device->GetDeviceRemovedReason());
  }
}

bool GraphicsDevice::TryWaitForGpu() noexcept
{
  const std::uint64_t awaited = m_fenceValues[m_frameIndex];
  if (FAILED(m_queue->Signal(m_fence.Get(), awaited)) || FAILED(m_fence->SetEventOnCompletion(awaited, m_fenceEvent.get())))
  {
    return false;
  }
  WaitForSingleObject(m_fenceEvent.get(), INFINITE);
  ++m_fenceValues[m_frameIndex];
  return true;
}

D3D12_CPU_DESCRIPTOR_HANDLE GraphicsDevice::RenderTargetView(std::uint32_t _index) const noexcept
{
  D3D12_CPU_DESCRIPTOR_HANDLE view = m_renderTargetHeap->GetCPUDescriptorHandleForHeapStart();
  view.ptr += static_cast<SIZE_T>(_index) * m_renderTargetViewBytes;
  return view;
}

} // namespace Neuron
