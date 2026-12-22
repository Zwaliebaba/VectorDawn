#pragma once

#include "CmoReader.h"

// CPU reference for Design/Art/Model. Use the same unscaled clock for the
// action layers and the rifle. Only the locomotion clock is speed-scaled.
namespace Game
{
struct SoldierLayers
{
  bool aiming = false;
  float pitchRadians = 0.f;
  float sinceShot = -1.f;
  float sinceHit = -1.f;
  float sinceReload = -1.f;
};

// Components of the incoming projectile velocity along the victim's
// right and forward vectors in the game world (ADR-007).
inline const wchar_t* FallClip(float _right, float _forward) noexcept
{
  if (std::abs(_right) > std::abs(_forward))
  {
    return _right > 0.f ? L"DeathRight" : L"DeathLeft";
  }
  return _forward > 0.f ? L"DeathForward" : L"Death";
}

inline bool IsFall(const std::wstring& _name)
{
  return _name == L"Death" || _name == L"DeathLeft" || _name == L"DeathRight" || _name == L"DeathForward";
}

inline bool IsLoop(const std::wstring& _name)
{
  return !IsFall(_name) && _name != L"Shoot" && _name != L"HitReaction" && _name != L"Reload" && _name != L"Jump";
}

// Construct once per animated instance, after handedness conversion. The mesh
// must outlive the sampler. All clip transforms in this rig are rigid.
class SoldierPose
{
  using Matrix = cmo::Float4x4;
  using Pose = std::vector<Matrix>;

  const cmo::Mesh& m_mesh;
  const cmo::Clip& m_shoot;
  const cmo::Clip& m_hit;
  const cmo::Clip& m_reload;
  size_t m_hips, m_spine, m_chest, m_neck, m_head;
  std::vector<size_t> m_upper;
  Pose m_ready, m_rest, m_action;

  const cmo::Clip& Clip(const wchar_t* _name) const
  {
    const auto* clip = cmo::FindClip(m_mesh, _name);
    if (!clip)
    {
      throw std::invalid_argument("Missing soldier animation");
    }
    return *clip;
  }

  size_t Bone(const wchar_t* _name) const
  {
    const auto index = cmo::FindBone(m_mesh, _name);
    if (index < 0)
    {
      throw std::invalid_argument("Missing soldier bone");
    }
    return static_cast<size_t>(index);
  }

  static Matrix Rotation(const Matrix& _matrix)
  {
    Matrix result = _matrix;
    result.m[3][0] = result.m[3][1] = result.m[3][2] = 0.f;
    return result;
  }

  static Matrix InverseRotation(const Matrix& _matrix)
  {
    Matrix result = cmo::Identity();
    for (int i = 0; i < 3; ++i)
    {
      for (int j = 0; j < 3; ++j)
      {
        result.m[i][j] = _matrix.m[j][i];
      }
    }
    return result;
  }

  static void SetRotation(Matrix& _target, const Matrix& _rotation)
  {
    for (int i = 0; i < 3; ++i)
    {
      for (int j = 0; j < 3; ++j)
      {
        _target.m[i][j] = _rotation.m[i][j];
      }
    }
  }

public:
  explicit SoldierPose(const cmo::Mesh& _mesh)
    : m_mesh(_mesh),
      m_shoot(Clip(L"Shoot")),
      m_hit(Clip(L"HitReaction")),
      m_reload(Clip(L"Reload")),
      m_hips(Bone(L"Hips")),
      m_spine(Bone(L"Spine")),
      m_chest(Bone(L"Chest")),
      m_neck(Bone(L"Neck")),
      m_head(Bone(L"Head"))
  {
    for (auto index : m_mesh.boneOrder)
    {
      for (int bone = static_cast<int>(index); bone >= 0; bone = m_mesh.bones[bone].data.parent)
      {
        if (static_cast<size_t>(bone) == m_spine)
        {
          m_upper.push_back(index);
          break;
        }
      }
    }
    cmo::SamplePose(m_mesh, &Clip(L"Aim"), 0.f, false, m_ready);
    cmo::SamplePose(m_mesh, &Clip(L"Idle"), 0.f, false, m_rest);
  }

  void Sample(const std::wstring& _base, float _baseSeconds, const SoldierLayers& _layers, Pose& _local)
  {
    cmo::SamplePose(m_mesh, &Clip(_base.c_str()), _baseSeconds, IsLoop(_base), _local);
    if (IsFall(_base))
    {
      return;
    }
    const bool reloading = _layers.sinceReload >= 0.f && _layers.sinceReload < m_reload.end;
    const bool firing = _layers.sinceShot >= 0.f && _layers.sinceShot < m_shoot.end;
    const bool sighted = _layers.aiming || reloading || firing || _base == L"Aim";
    if (sighted)
    {
      const Pose* upper = &m_ready;
      if (reloading || firing)
      {
        cmo::SamplePose(m_mesh, reloading ? &m_reload : &m_shoot, reloading ? _layers.sinceReload : _layers.sinceShot, false, m_action);
        upper = &m_action;
      }
      for (auto bone : m_upper)
      {
        _local[bone] = (*upper)[bone];
      }
      // Aim has its own hip yaw. Rebase the spine in model space, keeping
      // the moving pelvis and both leg chains exactly as sampled.
      auto pitch = cmo::Identity();
      pitch.m[1][1] = pitch.m[2][2] = std::cos(_layers.pitchRadians);
      pitch.m[2][1] = std::sin(_layers.pitchRadians);
      pitch.m[1][2] = -pitch.m[2][1];
      const auto torso = cmo::Mul((*upper)[m_spine], (*upper)[m_hips]);
      SetRotation(_local[m_spine], cmo::Mul(cmo::Mul(torso, pitch), InverseRotation(_local[m_hips])));
    }
    if (_layers.sinceHit >= 0.f && _layers.sinceHit < m_hit.end)
    {
      cmo::SamplePose(m_mesh, &m_hit, _layers.sinceHit, false, m_action);
      const auto chest = cmo::Mul(_local[m_chest], _local[m_spine]);
      // Apply the flinch relative to Idle. Both arms stay in the active
      // weapon pose. Counter-rotate the chest to preserve sighted fire.
      for (auto bone : {m_spine, m_chest, m_neck, m_head})
      {
        const auto delta = cmo::Mul(Rotation(m_action[bone]), InverseRotation(m_rest[bone]));
        SetRotation(_local[bone], cmo::Mul(delta, _local[bone]));
      }
      if (sighted)
      {
        SetRotation(_local[m_chest], cmo::Mul(chest, InverseRotation(_local[m_spine])));
      }
    }
  }
};
} // namespace Game
