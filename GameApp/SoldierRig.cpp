#include "pch.h"

#include "SoldierRig.h"

#include "SkinnedMeshData.h"

#include <string_view>
#include <system_error>
#include <utility>

namespace Game
{

namespace
{

// In the order of `SoldierClip`.
constexpr std::array<std::wstring_view, SOLDIER_CLIP_COUNT> CLIP_NAMES = {
  L"Idle",  L"Walk",   L"Run",         L"Sprint", L"StrafeLeft", L"StrafeRight", L"Aim",
  L"Shoot", L"Reload", L"HitReaction", L"Death",  L"DeathLeft",  L"DeathRight",  L"DeathForward"};

constexpr std::wstring_view MODEL_DIRECTORY = L"Design/Art/Model";
constexpr std::wstring_view SOLDIER_FILE = L"soldier.cmo";
constexpr std::wstring_view RIFLE_FILE = L"rifle_animated.cmo";

[[nodiscard]] bool FindBone(const Neuron::CmoMesh& _mesh, std::wstring_view _name, std::size_t& _outBone) noexcept
{
  const std::int32_t bone = Neuron::FindBone(_mesh, _name);
  if (bone < 0)
  {
    return false;
  }
  _outBone = static_cast<std::size_t>(bone);
  return true;
}

} // namespace

bool SoldierRig::Create(Neuron::CmoMesh _soldier, Neuron::CmoMesh _rifle, SoldierRig& _outRig)
{
  SoldierRig rig;
  rig.m_soldier = std::move(_soldier);
  rig.m_rifle = std::move(_rifle);
  if (rig.m_soldier.bones.empty() || rig.m_soldier.bones.size() > Neuron::MAX_SKIN_BONES ||
      rig.m_rifle.bones.size() > Neuron::MAX_SKIN_BONES)
  {
    return false;
  }
  Neuron::MirrorX(rig.m_soldier);
  Neuron::MirrorX(rig.m_rifle);
  // Both have to lay out for the skinned pipeline, so that whoever draws them does not find out later.
  Neuron::SkinnedMeshData laidOut;
  if (!Neuron::MakeSkinnedMeshData(rig.m_soldier, laidOut) || !Neuron::MakeSkinnedMeshData(rig.m_rifle, laidOut))
  {
    return false;
  }

  if (!FindBone(rig.m_soldier, L"Hips", rig.m_hips) || !FindBone(rig.m_soldier, L"Spine", rig.m_spine) ||
      !FindBone(rig.m_soldier, L"Chest", rig.m_chest) || !FindBone(rig.m_soldier, L"Neck", rig.m_neck) ||
      !FindBone(rig.m_soldier, L"Head", rig.m_head) || !FindBone(rig.m_soldier, L"R_HandSocket", rig.m_rifleSocket))
  {
    return false;
  }
  for (std::size_t clip = 0; clip < SOLDIER_CLIP_COUNT; ++clip)
  {
    const Neuron::CmoClip* const found = Neuron::FindClip(rig.m_soldier, CLIP_NAMES[clip]);
    if (found == nullptr)
    {
      return false;
    }
    rig.m_clips[clip] = static_cast<std::size_t>(found - rig.m_soldier.clips.data());
  }
  if (const Neuron::CmoClip* const reload = Neuron::FindClip(rig.m_rifle, L"Reload"); reload != nullptr)
  {
    rig.m_rifleReload = static_cast<std::int32_t>(reload - rig.m_rifle.clips.data());
  }

  // The bones are walked parents first, so a bone joins the upper body when its parent already has.
  std::vector<bool> isUpper(rig.m_soldier.bones.size(), false);
  for (const std::uint32_t bone : rig.m_soldier.boneOrder)
  {
    const std::int32_t parent = rig.m_soldier.bones[bone].parent;
    if (bone == rig.m_spine || (parent >= 0 && isUpper[static_cast<std::size_t>(parent)]))
    {
      isUpper[bone] = true;
      rig.m_upperBody.push_back(bone);
    }
  }

  Neuron::SampleClip(rig.m_soldier, rig.Clip(SoldierClip::Aim), rig.Clip(SoldierClip::Aim).startSeconds, false, rig.m_ready);
  Neuron::SampleClip(rig.m_soldier, rig.Clip(SoldierClip::Idle), rig.Clip(SoldierClip::Idle).startSeconds, false, rig.m_rest);
  _outRig = std::move(rig);
  return true;
}

bool SoldierRig::Load(const std::filesystem::path& _directory, SoldierRig& _outRig)
{
  Neuron::CmoModel soldier;
  Neuron::CmoModel rifle;
  if (Neuron::LoadCmo(_directory / SOLDIER_FILE, soldier) != Neuron::CmoFault::None ||
      Neuron::LoadCmo(_directory / RIFLE_FILE, rifle) != Neuron::CmoFault::None || soldier.meshes.empty() || rifle.meshes.empty())
  {
    return false;
  }
  return Create(std::move(soldier.meshes.front()), std::move(rifle.meshes.front()), _outRig);
}

std::filesystem::path FindSoldierModelDirectory(const std::filesystem::path& _start)
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(_start, ignored);
  while (!at.empty())
  {
    const std::filesystem::path candidate = at / MODEL_DIRECTORY;
    if (std::filesystem::is_regular_file(candidate / SOLDIER_FILE, ignored))
    {
      return candidate;
    }
    const std::filesystem::path above = at.parent_path();
    if (above == at)
    {
      break;
    }
    at = above;
  }
  return {};
}

} // namespace Game
