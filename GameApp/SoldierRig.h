#pragma once

#include "BonePose.h"
#include "CmoModel.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace Game
{

/// The clips the soldier is animated with (Design/03-mvp.md section 6), by the names the model file gives them.
enum class SoldierClip : std::uint8_t
{
  Idle,
  Walk,
  Run,
  Sprint,
  StrafeLeft,
  StrafeRight,
  Aim,
  Shoot,
  Reload,
  HitReaction,
  Death,
  DeathLeft,
  DeathRight,
  DeathForward
};

inline constexpr std::size_t SOLDIER_CLIP_COUNT = 14;

/// The soldier and the rifle as they come off disk, made ready to animate (ADR-020): both mirrored into
/// the left-handed world, with the bones and clips the animation needs found once, so that nothing looks
/// a name up while a frame is drawn. One rig serves every soldier; it does not change after it is made.
class SoldierRig
{
public:
  /// Take both meshes as the files hold them, right-handed. False when the soldier lacks a bone or a
  /// clip the animation needs, or either mesh has more bones than the skinned pipeline draws.
  [[nodiscard]] static bool Create(Neuron::CmoMesh _soldier, Neuron::CmoMesh _rifle, SoldierRig& _outRig);

  /// Read `soldier.cmo` and `rifle_animated.cmo` from a directory and make the rig from them.
  [[nodiscard]] static bool Load(const std::filesystem::path& _directory, SoldierRig& _outRig);

  [[nodiscard]] const Neuron::CmoMesh& Soldier() const noexcept
  {
    return m_soldier;
  }
  [[nodiscard]] const Neuron::CmoMesh& Rifle() const noexcept
  {
    return m_rifle;
  }
  [[nodiscard]] const Neuron::CmoClip& Clip(SoldierClip _clip) const noexcept
  {
    return m_soldier.clips[m_clips[static_cast<std::size_t>(_clip)]];
  }
  /// The rifle's own clip of the magazine leaving and coming back, or null when the rifle has none.
  [[nodiscard]] const Neuron::CmoClip* RifleReload() const noexcept
  {
    return m_rifleReload < 0 ? nullptr : &m_rifle.clips[static_cast<std::size_t>(m_rifleReload)];
  }

  [[nodiscard]] std::size_t Hips() const noexcept
  {
    return m_hips;
  }
  [[nodiscard]] std::size_t Spine() const noexcept
  {
    return m_spine;
  }
  [[nodiscard]] std::size_t Chest() const noexcept
  {
    return m_chest;
  }
  [[nodiscard]] std::size_t Neck() const noexcept
  {
    return m_neck;
  }
  [[nodiscard]] std::size_t Head() const noexcept
  {
    return m_head;
  }
  /// The bone the rifle hangs from: the rifle's own space, as the right hand holds it.
  [[nodiscard]] std::size_t RifleSocket() const noexcept
  {
    return m_rifleSocket;
  }
  /// The spine and every bone that hangs from it: what aims, fires and flinches while the legs go on walking.
  [[nodiscard]] std::span<const std::size_t> UpperBody() const noexcept
  {
    return m_upperBody;
  }

  /// The first moment of Aim: the rifle at the shoulder.
  [[nodiscard]] const Neuron::BonePose& ReadyPose() const noexcept
  {
    return m_ready;
  }
  /// The first moment of Idle: what a flinch is measured against.
  [[nodiscard]] const Neuron::BonePose& RestPose() const noexcept
  {
    return m_rest;
  }

private:
  Neuron::CmoMesh m_soldier;
  Neuron::CmoMesh m_rifle;
  std::array<std::size_t, SOLDIER_CLIP_COUNT> m_clips{};
  std::int32_t m_rifleReload = -1;
  std::size_t m_hips = 0;
  std::size_t m_spine = 0;
  std::size_t m_chest = 0;
  std::size_t m_neck = 0;
  std::size_t m_head = 0;
  std::size_t m_rifleSocket = 0;
  std::vector<std::size_t> m_upperBody;
  Neuron::BonePose m_ready;
  Neuron::BonePose m_rest;
};

/// The directory that holds the soldier's model files, looked for under `_start` and every directory
/// above it. Empty when none of them has it. The MVP runs from inside the repository and reads the
/// models where the design keeps them.
[[nodiscard]] std::filesystem::path FindSoldierModelDirectory(const std::filesystem::path& _start);

} // namespace Game
