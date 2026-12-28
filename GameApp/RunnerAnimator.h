#pragma once

#include <DirectXMath.h>

#include "BodyBreak.h"
#include "BodyJolt.h"
#include "BonePose.h"
#include "RunnerRig.h"

#include <vector>

namespace Game
{

/// What the animator is told of a runner each frame: where it is drawn, and how far its blow is wound up.
struct RunnerStance
{
  DirectX::XMFLOAT3 feet{};
  float yawRadians = 0.0f;
  float windUp = 0.0f; // 0 when it is not striking, rising to 1 at the moment the blow lands
};

// A runner that is hit is knocked whole, around the ground under it, and loses its line for a moment (ADR-098).
inline constexpr JoltSize RUNNER_HIT_JOLT = {.leanRadians = 0.13f, .twistRadians = 0.40f};

/// The matrix that stands a runner's model at its feet, facing its yaw.
[[nodiscard]] DirectX::XMMATRIX XM_CALLCONV RunnerWorld(DirectX::FXMVECTOR _feet, float _yawRadians) noexcept;

/// What one runner's body is doing (ADR-036). Unlike a soldier's, a runner's clips each move the whole
/// body, so they are blended whole: Idle and Run by how fast the feet go, Strike over both while a blow
/// is wound up and for as long as the arm takes to come back, Flinch over all of it for a moment, and
/// Death in place of everything.
///
/// The rig is not owned, and has to outlive the animator.
class RunnerAnimator
{
public:
  explicit RunnerAnimator(const RunnerRig& _rig);

  /// Move the body on by a frame. The stride is read from how far the feet moved since the last call.
  void Update(float _deltaSeconds, const RunnerStance& _stance);

  /// Start a flinch.
  void Hit() noexcept;
  /// Stumble: a shot landed at a point of the world, going in a direction.
  void XM_CALLCONV Jolt(DirectX::FXMVECTOR _point, DirectX::FXMVECTOR _direction, const JoltSize& _size) noexcept;
  /// Fall apart, from the pose the body is in.
  void Kill();
  /// It fell before anybody here saw it: there is nothing left of it to see.
  void FellLongAgo();
  /// Stand again, as new.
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
  /// Where in the Strike clip the body is, or 0 when it is not striking.
  [[nodiscard]] float StrikeSeconds() const noexcept
  {
    return m_strikeSeconds;
  }
  /// How much of the body's motion is Run and not Idle, from 0 to 1.
  [[nodiscard]] float RunAmount() const noexcept
  {
    return m_run;
  }
  /// Where in its stride the body is, from 0 to 1.
  [[nodiscard]] float StridePhase() const noexcept
  {
    return m_stridePhase;
  }
  [[nodiscard]] const Neuron::BonePose& Pose() const noexcept
  {
    return m_pose;
  }

  /// Every bone's matrix from the bone to the model, in the pose the body is in.
  [[nodiscard]] const std::vector<DirectX::XMFLOAT4X4>& BoneToModel() const noexcept
  {
    return m_boneToModel;
  }

  /// What the skinned pipeline draws the runner with, standing at `_modelToWorld`.
  void XM_CALLCONV Palette(DirectX::FXMMATRIX _modelToWorld, std::vector<DirectX::XMFLOAT4X4>& _outPalette) const;

private:
  void Evaluate();

  const RunnerRig* m_rig;
  Neuron::BonePose m_pose;
  Neuron::BonePose m_scratch;
  Neuron::BonePose m_blended;
  Neuron::BonePose m_fallFrom;
  std::vector<DirectX::XMFLOAT4X4> m_boneToModel;
  DirectX::XMFLOAT3 m_feet{};
  BodyJolt m_jolt;
  float m_yawRadians = 0.0f;
  float m_metersPerSecond = 0.0f;
  float m_idleSeconds = 0.0f;
  float m_stridePhase = 0.0f;
  float m_run = 0.0f;
  float m_strikeSeconds = 0.0f;
  float m_strike = 0.0f;           // how much of the pose is Strike's
  float m_sinceHitSeconds = -1.0f; // below zero: not flinching
  float m_sinceDeathSeconds = 0.0f;
  bool m_hasStance = false;
  bool m_dead = false;
};

} // namespace Game
