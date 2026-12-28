#pragma once

#include <DirectXMath.h>

#include "BodyBreak.h"
#include "BodyJolt.h"
#include "BonePose.h"
#include "SoldierRig.h"

#include <cstdint>
#include <vector>

namespace Game
{

// How the soldier moves between poses (ADR-020). Every number is a first guess, tuned by looking.

// A change of gait is blended over this long, so that the hips, which ride 10 to 14 centimeters lower in
// every gait than standing, travel there and do not jump.
inline constexpr float GAIT_FADE_SECONDS = 0.18f;
// The rifle comes up to the shoulder, and goes back down, over this long.
inline constexpr float SIGHT_FADE_SECONDS = 0.12f;
// A fall takes over from whatever the body was doing over this long.
inline constexpr float FALL_FADE_SECONDS = 0.10f;
// The rifle stays at the shoulder this long after a shot. The slower weapon fires every sixth of a
// second and its recoil lasts a tenth, so without a hold the rifle would drop between shots.
inline constexpr float SIGHT_HOLD_SECONDS = 1.5f;

// The Shoot clip was authored for a rifle seen from the side. Seen from behind it has to go further, and
// the shoulders with it: the clip is played this much beyond itself, and the chest rocks back by this much.
inline constexpr float RECOIL_SCALE = 1.6f;
inline constexpr JoltSize RECOIL_JOLT = {.leanRadians = 0.05f};
// What a hit does to the body from the hips up (ADR-098), and what the hit that breaks the shield adds to it.
inline constexpr JoltSize HIT_JOLT = {.leanRadians = 0.13f, .twistRadians = 0.30f};
inline constexpr JoltSize SHIELD_BREAK_JOLT = {.leanRadians = 0.07f, .twistRadians = 0.25f};

// Below the first speed a soldier stands; below the second it walks; above the third it sprints.
// Each line is fuzzy by GAIT_HYSTERESIS_METERS_PER_SECOND so a speed that sits on one does not flicker.
inline constexpr float STAND_BELOW_METERS_PER_SECOND = 0.4f;
inline constexpr float WALK_BELOW_METERS_PER_SECOND = 2.5f;
inline constexpr float SPRINT_ABOVE_METERS_PER_SECOND = 6.5f;
inline constexpr float GAIT_HYSTERESIS_METERS_PER_SECOND = 0.2f;
// The speed the Walk clip's feet are planted for. Tuning.h has no walk speed; this is the model's.
inline constexpr float WALK_CLIP_METERS_PER_SECOND = 1.6f;

// Feet that move further than this between two updates were put somewhere else, not walked there.
inline constexpr float TELEPORT_METERS = 3.0f;
// The measured speed follows the feet over about this long, so one uneven frame does not change the gait.
inline constexpr float VELOCITY_SMOOTHING_SECONDS = 0.08f;
// An update longer than this is a stall, and is animated as this long.
inline constexpr float MAX_UPDATE_SECONDS = 0.25f;

/// What the legs are doing.
enum class SoldierGait : std::uint8_t
{
  Idle,
  Walk,
  Run,
  RunBack, // the Run clip played backward: the model has no clip for backing up
  Sprint,
  StrafeLeft,
  StrafeRight
};

/// Where a soldier is and where it looks, for one update. Angles follow ADR-007.
struct SoldierStance
{
  DirectX::XMFLOAT3 feet{};
  float yawRadians = 0.0f;
  float pitchRadians = 0.0f;
  bool aiming = false; // hold the rifle at the shoulder even when no shot was fired lately
};

/// The gait for a velocity given along the soldier's own forward and right, starting from the gait it is in.
[[nodiscard]] SoldierGait PickGait(SoldierGait _current, float _forwardMetersPerSecond, float _rightMetersPerSecond) noexcept;

/// The fall for a shot that travels along the victim's own right and forward: the body goes the way the
/// shot was going. A shot with no level direction knocks it backward.
[[nodiscard]] SoldierClip FallClipOf(float _right, float _forward) noexcept;

/// The matrix that stands the soldier model in the world: turned to its yaw, with its feet at a point.
[[nodiscard]] DirectX::XMMATRIX XM_CALLCONV SoldierWorld(DirectX::FXMVECTOR _feet, float _yawRadians) noexcept;

/// One soldier's body over time (ADR-020). It is told where the soldier is each frame and what happened
/// to it, and gives the pose to draw: legs that follow the ground covered, the rifle brought up and
/// pitched to the aim, recoil, a flinch, and a fall, each blended in so that nothing jumps.
///
/// The rig is not owned, and has to outlive the animator.
class SoldierAnimator
{
public:
  explicit SoldierAnimator(const SoldierRig& _rig);

  /// Advance by a frame. The legs are driven by how far the feet moved since the last update.
  void Update(float _deltaSeconds, const SoldierStance& _stance);

  /// The soldier fired: recoil starts, and the rifle stays at the shoulder for a while.
  void Fire() noexcept;
  /// The soldier was hit: a flinch is added on top of whatever it is doing.
  void Hit() noexcept;
  /// The soldier was knocked by a shot that landed at a point of the world, going in a direction: the body
  /// gives way from the hips up, and the feet stay.
  void XM_CALLCONV Jolt(DirectX::FXMVECTOR _point, DirectX::FXMVECTOR _direction, const JoltSize& _size) noexcept;
  /// The soldier changes magazine. Nothing in the MVP calls for it yet: the simulation has no magazine.
  void Reload() noexcept;
  /// The soldier died of a shot travelling in a world direction. It falls the way the shot was going, once.
  void XM_CALLCONV Kill(DirectX::FXMVECTOR _shotDirection);
  /// The soldier fell before anybody here saw it: there is nothing left of it to see.
  void FellLongAgo();
  /// The soldier is alive again, standing, wherever the next update puts it.
  void Revive();

  [[nodiscard]] bool IsDead() const noexcept
  {
    return m_dead;
  }
  /// How far the fallen body has come apart, from 0, whole, to 1, gone.
  [[nodiscard]] float Broken() const noexcept
  {
    return m_dead ? BreakAmount(m_sinceDeathSeconds) : 0.0f;
  }
  [[nodiscard]] SoldierGait Gait() const noexcept
  {
    return m_gait;
  }
  /// How far the rifle is up at the shoulder, from 0 to 1.
  [[nodiscard]] float SightWeight() const noexcept
  {
    return m_sight;
  }

  /// Every bone in its parent, as of the last update.
  [[nodiscard]] const Neuron::BonePose& Pose() const noexcept
  {
    return m_pose;
  }
  /// Every bone's matrix from the bone to the soldier model, as of the last update.
  [[nodiscard]] const std::vector<DirectX::XMFLOAT4X4>& BoneToModel() const noexcept
  {
    return m_boneToModel;
  }
  /// Every rifle bone's matrix from the bone to the soldier model: the rifle in the right hand.
  [[nodiscard]] const std::vector<DirectX::XMFLOAT4X4>& RifleBoneToModel() const noexcept
  {
    return m_rifleBoneToModel;
  }

  /// The palettes the skinned pipeline draws the soldier and its rifle with, for a soldier stood in the
  /// world by `_modelToWorld`.
  void XM_CALLCONV SoldierPalette(DirectX::FXMMATRIX _modelToWorld, std::vector<DirectX::XMFLOAT4X4>& _outPalette) const;
  void XM_CALLCONV RiflePalette(DirectX::FXMMATRIX _modelToWorld, std::vector<DirectX::XMFLOAT4X4>& _outPalette) const;

  /// The tip of the rifle's barrel in the soldier model, for a flash or the start of a bolt.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV MuzzleInModel() const noexcept;

private:
  void SampleGait(Neuron::BonePose& _outPose) const;
  void Evaluate();
  void EvaluateLiving();
  void EvaluateRifle();
  [[nodiscard]] bool IsFiring() const noexcept;
  [[nodiscard]] bool IsReloading() const noexcept;

  const SoldierRig* m_rig;
  Neuron::BonePose m_pose;       // what is drawn
  Neuron::BonePose m_locomotion; // the legs' pose over the whole body, before anything is layered on it
  Neuron::BonePose m_gaitFrom;   // the locomotion pose a change of gait started from
  Neuron::BonePose m_fallFrom;   // the pose a fall started from
  Neuron::BonePose m_sampled;    // scratch
  Neuron::BonePose m_action;     // scratch
  Neuron::BonePose m_riflePose;
  std::vector<DirectX::XMFLOAT4X4> m_boneToModel;
  std::vector<DirectX::XMFLOAT4X4> m_rifleBoneToModel;
  DirectX::XMFLOAT3 m_feet{};
  DirectX::XMFLOAT3 m_velocity{}; // level, smoothed
  BodyJolt m_jolt;
  float m_yawRadians = 0.0f;
  float m_pitchRadians = 0.0f;
  float m_idleSeconds = 0.0f;
  float m_gaitPhase = 0.0f; // how far through a stride, from 0 to 1; gaits hand it to each other so the feet stay in step
  float m_gaitFadeSeconds = GAIT_FADE_SECONDS;
  float m_sight = 0.0f;
  float m_sinceShotSeconds = -1.0f; // negative when there is none to play
  float m_sinceHitSeconds = -1.0f;
  float m_sinceReloadSeconds = -1.0f;
  float m_sinceDeathSeconds = 0.0f;
  SoldierGait m_gait = SoldierGait::Idle;
  SoldierClip m_fall = SoldierClip::Death;
  bool m_hasStance = false;
  bool m_dead = false;
};

} // namespace Game
