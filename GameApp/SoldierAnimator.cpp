#include "pch.h"

#include "SoldierAnimator.h"

#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Game
{

namespace
{

// The tip of the barrel in the rifle's own space (Design/Art/Model/README.md). It lies on the mirror plane.
constexpr Neuron::Vec3 MUZZLE_IN_RIFLE{0.0f, 0.10f, 0.56f};
// The legs never cycle faster than a sprint and a little: a dash covers ground without a stride of its own.
constexpr float MAX_STRIDE_METERS_PER_SECOND = LIGHT_SPRINT_METERS_PER_SECOND * 1.1f;

[[nodiscard]] float LengthSeconds(const Neuron::CmoClip& _clip) noexcept
{
  return _clip.endSeconds - _clip.startSeconds;
}

[[nodiscard]] SoldierClip ClipOf(SoldierGait _gait) noexcept
{
  switch (_gait)
  {
  case SoldierGait::Walk:
    return SoldierClip::Walk;
  case SoldierGait::Run:
  case SoldierGait::RunBack:
    return SoldierClip::Run;
  case SoldierGait::Sprint:
    return SoldierClip::Sprint;
  case SoldierGait::StrafeLeft:
    return SoldierClip::StrafeLeft;
  case SoldierGait::StrafeRight:
    return SoldierClip::StrafeRight;
  case SoldierGait::Idle:
    break;
  }
  return SoldierClip::Idle;
}

// The speed over the ground at which a gait's clip keeps its planted foot still.
[[nodiscard]] float ClipMetersPerSecond(SoldierGait _gait) noexcept
{
  switch (_gait)
  {
  case SoldierGait::Walk:
    return WALK_CLIP_METERS_PER_SECOND;
  case SoldierGait::Sprint:
    return LIGHT_SPRINT_METERS_PER_SECOND;
  case SoldierGait::Idle:
  case SoldierGait::Run:
  case SoldierGait::RunBack:
  case SoldierGait::StrafeLeft:
  case SoldierGait::StrafeRight:
    break;
  }
  return LIGHT_RUN_METERS_PER_SECOND;
}

[[nodiscard]] float Toward(float _value, float _target, float _step) noexcept
{
  return _value < _target ? std::min(_value + _step, _target) : std::max(_value - _step, _target);
}

} // namespace

SoldierGait PickGait(SoldierGait _current, float _forwardMetersPerSecond, float _rightMetersPerSecond) noexcept
{
  const float speed = std::hypot(_forwardMetersPerSecond, _rightMetersPerSecond);
  const float fuzz = GAIT_HYSTERESIS_METERS_PER_SECOND;
  if (!(speed >= STAND_BELOW_METERS_PER_SECOND + (_current == SoldierGait::Idle ? fuzz : -fuzz)))
  {
    return SoldierGait::Idle;
  }

  // Sideways when more of the speed is across than along, with the same reluctance to change.
  const bool wasSideways = _current == SoldierGait::StrafeLeft || _current == SoldierGait::StrafeRight;
  if (std::abs(_rightMetersPerSecond) > std::abs(_forwardMetersPerSecond) * (wasSideways ? 0.8f : 1.25f))
  {
    return _rightMetersPerSecond > 0.0f ? SoldierGait::StrafeRight : SoldierGait::StrafeLeft;
  }
  if (_forwardMetersPerSecond < 0.0f)
  {
    return SoldierGait::RunBack;
  }
  if (speed > SPRINT_ABOVE_METERS_PER_SECOND + (_current == SoldierGait::Sprint ? -fuzz : fuzz))
  {
    return SoldierGait::Sprint;
  }
  if (speed < WALK_BELOW_METERS_PER_SECOND + (_current == SoldierGait::Walk ? fuzz : -fuzz))
  {
    return SoldierGait::Walk;
  }
  return SoldierGait::Run;
}

SoldierClip FallClipOf(float _right, float _forward) noexcept
{
  if (std::abs(_right) > std::abs(_forward))
  {
    return _right > 0.0f ? SoldierClip::DeathRight : SoldierClip::DeathLeft;
  }
  return _forward > 0.0f ? SoldierClip::DeathForward : SoldierClip::Death;
}

DirectX::XMFLOAT4X4 SoldierWorld(const Neuron::Vec3& _feet, float _yawRadians) noexcept
{
  return Neuron::ToMatrix({.translation = _feet, .rotation = Neuron::YawRotation(_yawRadians)});
}

SoldierAnimator::SoldierAnimator(const SoldierRig& _rig)
  : m_rig(&_rig)
{
  Evaluate();
}

void SoldierAnimator::Update(float _deltaSeconds, const SoldierStance& _stance)
{
  const float deltaSeconds = std::isfinite(_deltaSeconds) ? std::clamp(_deltaSeconds, 0.0f, MAX_UPDATE_SECONDS) : 0.0f;

  if (m_hasStance && deltaSeconds > 0.0f)
  {
    Neuron::Vec3 moved = _stance.feet - m_feet;
    moved.y = 0.0f;
    if (Neuron::Length(moved) <= TELEPORT_METERS)
    {
      const Neuron::Vec3 measured = moved * (1.0f / deltaSeconds);
      m_velocity = m_velocity + (measured - m_velocity) * std::min(1.0f, deltaSeconds / VELOCITY_SMOOTHING_SECONDS);
    }
  }
  m_feet = _stance.feet;
  m_yawRadians = _stance.yawRadians;
  m_pitchRadians = _stance.pitchRadians;
  m_hasStance = true;

  if (m_dead)
  {
    m_sinceDeathSeconds += deltaSeconds;
    Evaluate();
    return;
  }

  if (m_sinceShotSeconds >= 0.0f)
  {
    m_sinceShotSeconds += deltaSeconds;
    if (m_sinceShotSeconds >= SIGHT_HOLD_SECONDS)
    {
      m_sinceShotSeconds = -1.0f;
    }
  }
  if (m_sinceHitSeconds >= 0.0f)
  {
    m_sinceHitSeconds += deltaSeconds;
    if (m_sinceHitSeconds >= LengthSeconds(m_rig->Clip(SoldierClip::HitReaction)))
    {
      m_sinceHitSeconds = -1.0f;
    }
  }
  if (m_sinceReloadSeconds >= 0.0f)
  {
    m_sinceReloadSeconds += deltaSeconds;
    if (m_sinceReloadSeconds >= LengthSeconds(m_rig->Clip(SoldierClip::Reload)))
    {
      m_sinceReloadSeconds = -1.0f;
    }
  }

  // The velocity along the soldier's own forward and right (ADR-007: a yaw of zero faces +Z, positive turns toward +X).
  const float sine = std::sin(m_yawRadians);
  const float cosine = std::cos(m_yawRadians);
  const float forward = m_velocity.x * sine + m_velocity.z * cosine;
  const float right = m_velocity.x * cosine - m_velocity.z * sine;
  const SoldierGait gait = PickGait(m_gait, forward, right);
  if (gait != m_gait)
  {
    // The blend starts from the pose the legs are in, wherever an earlier blend had got to.
    m_gaitFrom = m_locomotion;
    m_gaitFadeSeconds = 0.0f;
    if (m_gait == SoldierGait::Idle)
    {
      m_gaitPhase = 0.0f;
    }
    m_gait = gait;
  }
  else
  {
    m_gaitFadeSeconds = std::min(m_gaitFadeSeconds + deltaSeconds, GAIT_FADE_SECONDS);
  }

  m_idleSeconds = std::fmod(m_idleSeconds + deltaSeconds, std::max(LengthSeconds(m_rig->Clip(SoldierClip::Idle)), 1.0e-3f));
  if (m_gait != SoldierGait::Idle)
  {
    // The stride follows the ground covered: one cycle of the clip for every stretch its feet were planted for.
    const float strideMeters = ClipMetersPerSecond(m_gait) * LengthSeconds(m_rig->Clip(ClipOf(m_gait)));
    const float speed = std::min(std::hypot(forward, right), MAX_STRIDE_METERS_PER_SECOND);
    if (strideMeters > 0.0f)
    {
      m_gaitPhase += speed * deltaSeconds / strideMeters;
      m_gaitPhase -= std::floor(m_gaitPhase);
    }
  }

  const bool sighted = _stance.aiming || m_sinceShotSeconds >= 0.0f || IsReloading();
  m_sight = Toward(m_sight, sighted ? 1.0f : 0.0f, deltaSeconds / SIGHT_FADE_SECONDS);

  Evaluate();
}

void SoldierAnimator::Fire() noexcept
{
  if (!m_dead)
  {
    m_sinceShotSeconds = 0.0f;
  }
}

void SoldierAnimator::Hit() noexcept
{
  if (!m_dead)
  {
    m_sinceHitSeconds = 0.0f;
  }
}

void SoldierAnimator::Reload() noexcept
{
  if (!m_dead)
  {
    m_sinceReloadSeconds = 0.0f;
  }
}

void SoldierAnimator::Kill(const Neuron::Vec3& _shotDirection)
{
  if (m_dead)
  {
    return;
  }
  const float sine = std::sin(m_yawRadians);
  const float cosine = std::cos(m_yawRadians);
  m_fall = FallClipOf(_shotDirection.x * cosine - _shotDirection.z * sine, _shotDirection.x * sine + _shotDirection.z * cosine);
  m_fallFrom = m_pose;
  m_sinceDeathSeconds = 0.0f;
  m_dead = true;
  Evaluate();
}

void SoldierAnimator::Revive()
{
  m_velocity = {};
  m_idleSeconds = 0.0f;
  m_gaitPhase = 0.0f;
  m_gaitFadeSeconds = GAIT_FADE_SECONDS;
  m_sight = 0.0f;
  m_sinceShotSeconds = -1.0f;
  m_sinceHitSeconds = -1.0f;
  m_sinceReloadSeconds = -1.0f;
  m_sinceDeathSeconds = 0.0f;
  m_gait = SoldierGait::Idle;
  m_hasStance = false;
  m_dead = false;
  Evaluate();
}

void SoldierAnimator::SoldierPalette(const DirectX::XMFLOAT4X4& _modelToWorld, std::vector<DirectX::XMFLOAT4X4>& _outPalette) const
{
  Neuron::ComputeSkinPalette(m_rig->Soldier(), m_boneToModel, _modelToWorld, _outPalette);
}

void SoldierAnimator::RiflePalette(const DirectX::XMFLOAT4X4& _modelToWorld, std::vector<DirectX::XMFLOAT4X4>& _outPalette) const
{
  if (m_rig->Rifle().bones.empty())
  {
    // A rifle without bones hangs whole from the hand.
    _outPalette.assign(1, Neuron::Concatenate(m_rifleBoneToModel.front(), _modelToWorld));
    return;
  }
  Neuron::ComputeSkinPalette(m_rig->Rifle(), m_rifleBoneToModel, _modelToWorld, _outPalette);
}

Neuron::Vec3 SoldierAnimator::MuzzleInModel() const noexcept
{
  return Neuron::TransformPoint(MUZZLE_IN_RIFLE, m_boneToModel[m_rig->RifleSocket()]);
}

bool SoldierAnimator::IsFiring() const noexcept
{
  return m_sinceShotSeconds >= 0.0f && m_sinceShotSeconds < LengthSeconds(m_rig->Clip(SoldierClip::Shoot));
}

bool SoldierAnimator::IsReloading() const noexcept
{
  return m_sinceReloadSeconds >= 0.0f;
}

void SoldierAnimator::SampleGait(Neuron::BonePose& _outPose) const
{
  const Neuron::CmoMesh& soldier = m_rig->Soldier();
  if (m_gait == SoldierGait::Idle)
  {
    const Neuron::CmoClip& idle = m_rig->Clip(SoldierClip::Idle);
    Neuron::SampleClip(soldier, idle, idle.startSeconds + m_idleSeconds, true, _outPose);
    return;
  }
  const Neuron::CmoClip& clip = m_rig->Clip(ClipOf(m_gait));
  const float phase = m_gait == SoldierGait::RunBack ? 1.0f - m_gaitPhase : m_gaitPhase;
  Neuron::SampleClip(soldier, clip, clip.startSeconds + phase * LengthSeconds(clip), true, _outPose);
}

void SoldierAnimator::Evaluate()
{
  const Neuron::CmoMesh& soldier = m_rig->Soldier();
  if (m_dead)
  {
    // A fall is the whole body's, and holds its last pose.
    const Neuron::CmoClip& fall = m_rig->Clip(m_fall);
    Neuron::SampleClip(soldier, fall, fall.startSeconds + m_sinceDeathSeconds, false, m_sampled);
    Neuron::BlendPoses(m_fallFrom, m_sampled, Neuron::SmoothStep(m_sinceDeathSeconds / FALL_FADE_SECONDS), m_pose);
  }
  else
  {
    EvaluateLiving();
  }
  Neuron::ComputeBoneMatrices(soldier, m_pose, m_boneToModel);
  EvaluateRifle();
}

void SoldierAnimator::EvaluateLiving()
{
  const Neuron::CmoMesh& soldier = m_rig->Soldier();

  SampleGait(m_sampled);
  if (m_gaitFadeSeconds < GAIT_FADE_SECONDS && m_gaitFrom.size() == m_sampled.size())
  {
    Neuron::BlendPoses(m_gaitFrom, m_sampled, Neuron::SmoothStep(m_gaitFadeSeconds / GAIT_FADE_SECONDS), m_locomotion);
  }
  else
  {
    m_locomotion = m_sampled;
  }
  m_pose = m_locomotion;

  const std::size_t hips = m_rig->Hips();
  const std::size_t spine = m_rig->Spine();
  const std::size_t chest = m_rig->Chest();
  const float sight = Neuron::SmoothStep(m_sight);

  if (sight > 0.0f)
  {
    // The upper body is the shouldered rifle's: held ready, recoiling, or changing magazine.
    const Neuron::BonePose* upper = &m_rig->ReadyPose();
    if (IsReloading())
    {
      const Neuron::CmoClip& reload = m_rig->Clip(SoldierClip::Reload);
      Neuron::SampleClip(soldier, reload, reload.startSeconds + m_sinceReloadSeconds, false, m_action);
      upper = &m_action;
    }
    else if (IsFiring())
    {
      const Neuron::CmoClip& shoot = m_rig->Clip(SoldierClip::Shoot);
      Neuron::SampleClip(soldier, shoot, shoot.startSeconds + m_sinceShotSeconds, false, m_action);
      upper = &m_action;
    }
    // The aiming clips turn the hips a little, and the legs' clip turns them its own way. The spine is
    // set so that the torso faces where it does in the aiming clip, pitched to the aim, whatever the
    // moving hips under it are doing. The hips and the legs stay exactly as the gait has them.
    const Neuron::Quaternion torso = Neuron::Concatenate((*upper)[spine].rotation, (*upper)[hips].rotation);
    const Neuron::Quaternion aimed = Neuron::Concatenate(torso, Neuron::PitchRotation(m_pitchRadians));
    for (const std::size_t bone : m_rig->UpperBody())
    {
      Neuron::BoneTransform target = (*upper)[bone];
      if (bone == spine)
      {
        target.rotation = Neuron::Concatenate(aimed, Neuron::Conjugate(m_locomotion[hips].rotation));
      }
      m_pose[bone] = Neuron::Blend(m_locomotion[bone], target, sight);
    }
  }

  if (m_sinceHitSeconds >= 0.0f)
  {
    // The flinch is how far the hit clip has turned each bone from rest, added to what the bone is doing.
    // The arms keep the weapon's pose. While the rifle is up the chest gives the turn back, so the
    // barrel goes on pointing where it did and only the spine and the head show the hit.
    const Neuron::CmoClip& hit = m_rig->Clip(SoldierClip::HitReaction);
    Neuron::SampleClip(soldier, hit, hit.startSeconds + m_sinceHitSeconds, false, m_action);
    const Neuron::BonePose& rest = m_rig->RestPose();
    const Neuron::Quaternion chestInHips = Neuron::Concatenate(m_pose[chest].rotation, m_pose[spine].rotation);
    for (const std::size_t bone : {spine, chest, m_rig->Neck(), m_rig->Head()})
    {
      const Neuron::Quaternion flinch = Neuron::Concatenate(m_action[bone].rotation, Neuron::Conjugate(rest[bone].rotation));
      m_pose[bone].rotation = Neuron::Concatenate(flinch, m_pose[bone].rotation);
    }
    if (sight > 0.0f)
    {
      const Neuron::Quaternion steady = Neuron::Concatenate(chestInHips, Neuron::Conjugate(m_pose[spine].rotation));
      m_pose[chest].rotation = Neuron::Slerp(m_pose[chest].rotation, steady, sight);
    }
  }
}

void SoldierAnimator::EvaluateRifle()
{
  // The socket is the rifle's own space as the right hand holds it, so the rifle's bones follow it.
  const Neuron::CmoMesh& rifle = m_rig->Rifle();
  const DirectX::XMFLOAT4X4& socket = m_boneToModel[m_rig->RifleSocket()];
  if (rifle.bones.empty())
  {
    m_rifleBoneToModel.assign(1, socket);
    return;
  }
  const Neuron::CmoClip* const reload = m_rig->RifleReload();
  if (reload != nullptr && IsReloading() && !m_dead)
  {
    // The magazine moves with the hand that holds it: the same clock as the soldier's own reload.
    Neuron::SampleClip(rifle, *reload, reload->startSeconds + m_sinceReloadSeconds, false, m_riflePose);
  }
  else
  {
    Neuron::BindPose(rifle, m_riflePose);
  }
  Neuron::ComputeBoneMatrices(rifle, m_riflePose, m_rifleBoneToModel);
  for (DirectX::XMFLOAT4X4& boneToModel : m_rifleBoneToModel)
  {
    boneToModel = Neuron::Concatenate(boneToModel, socket);
  }
}

} // namespace Game
