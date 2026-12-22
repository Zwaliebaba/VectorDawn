#include "pch.h"

#include "RunnerRig.h"

#include "SkinnedMeshData.h"

#include <string_view>
#include <utility>

namespace Game
{

namespace
{

// In the order of `RunnerClip`.
constexpr std::array<std::wstring_view, RUNNER_CLIP_COUNT> CLIP_NAMES = {L"Idle", L"Run", L"Strike", L"Flinch", L"Death"};

constexpr std::wstring_view RUNNER_FILE = L"runner.cmo";

} // namespace

bool RunnerRig::Create(Neuron::CmoMesh _runner, RunnerRig& _outRig)
{
  RunnerRig rig;
  rig.m_runner = std::move(_runner);
  if (rig.m_runner.bones.empty() || rig.m_runner.bones.size() > Neuron::MAX_SKIN_BONES)
  {
    return false;
  }
  Neuron::MirrorX(rig.m_runner);
  // It has to lay out for the skinned pipeline, so that whoever draws it does not find out later.
  Neuron::SkinnedMeshData laidOut;
  if (!Neuron::MakeSkinnedMeshData(rig.m_runner, laidOut))
  {
    return false;
  }
  for (std::size_t clip = 0; clip < RUNNER_CLIP_COUNT; ++clip)
  {
    const Neuron::CmoClip* const found = Neuron::FindClip(rig.m_runner, CLIP_NAMES[clip]);
    if (found == nullptr || !(found->endSeconds > found->startSeconds))
    {
      return false;
    }
    rig.m_clips[clip] = static_cast<std::size_t>(found - rig.m_runner.clips.data());
  }
  _outRig = std::move(rig);
  return true;
}

bool RunnerRig::Load(const std::filesystem::path& _directory, RunnerRig& _outRig)
{
  Neuron::CmoModel runner;
  if (Neuron::LoadCmo(_directory / RUNNER_FILE, runner) != Neuron::CmoFault::None || runner.meshes.empty())
  {
    return false;
  }
  return Create(std::move(runner.meshes.front()), _outRig);
}

} // namespace Game
