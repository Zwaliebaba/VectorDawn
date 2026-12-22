#pragma once

#include "CmoModel.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>

namespace Game
{

/// The clips the runner is animated with (Design/Art/Model/README.md, "The runner"), by the names the model file gives them.
enum class RunnerClip : std::uint8_t
{
  Idle,
  Run,
  Strike,
  Flinch,
  Death
};

inline constexpr std::size_t RUNNER_CLIP_COUNT = 5;

/// The moment of the Strike clip at which the blow lands (Design/Art/Model/README.md).
inline constexpr float RUNNER_STRIKE_LANDS_SECONDS = 0.4f;

/// The runner as it comes off disk, made ready to animate (ADR-032): mirrored into the left-handed world,
/// with its clips found once. One rig serves every runner; it does not change after it is made.
class RunnerRig
{
public:
  /// Take the mesh as the file holds it, right-handed. False when it lacks a clip the animation needs,
  /// or does not lay out for the skinned pipeline.
  [[nodiscard]] static bool Create(Neuron::CmoMesh _runner, RunnerRig& _outRig);

  /// Read `runner.cmo` from a directory and make the rig from it.
  [[nodiscard]] static bool Load(const std::filesystem::path& _directory, RunnerRig& _outRig);

  [[nodiscard]] const Neuron::CmoMesh& Mesh() const noexcept
  {
    return m_runner;
  }
  [[nodiscard]] const Neuron::CmoClip& Clip(RunnerClip _clip) const noexcept
  {
    return m_runner.clips[m_clips[static_cast<std::size_t>(_clip)]];
  }

private:
  Neuron::CmoMesh m_runner;
  std::array<std::size_t, RUNNER_CLIP_COUNT> m_clips{};
};

} // namespace Game
