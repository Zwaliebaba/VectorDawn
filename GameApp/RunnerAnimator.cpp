#include "pch.h"

#include "RunnerAnimator.h"

#include "Tuning.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

// A frame longer than this is a hitch, and the body does not try to catch up with it.
constexpr float MAX_UPDATE_SECONDS = 0.1f;
// Feet that moved further than this in one frame were put somewhere else, and did not run there.
constexpr float TELEPORT_METERS = 3.0f;
constexpr float SPEED_SMOOTHING_SECONDS = 0.1f;
// Below this the body stands, and breathes as Idle has it.
constexpr float RUN_ABOVE_METERS_PER_SECOND = 1.0f;
constexpr float RUN_FADE_SECONDS = 0.12f;
constexpr float STRIKE_FADE_SECONDS = 0.08f;
constexpr float DEATH_FADE_SECONDS = 0.1f;

[[nodiscard]] float LengthSeconds(const Neuron::CmoClip& _clip) noexcept
{
  return _clip.endSeconds - _clip.startSeconds;
}

[[nodiscard]] float Toward(float _value, float _target, float _step) noexcept
{
  return _value < _target ? std::min(_value + _step, _target) : std::max(_value - _step, _target);
}

} // namespace

XMMATRIX XM_CALLCONV RunnerWorld(FXMVECTOR _feet, float _yawRadians) noexcept
{
  return XMMatrixAffineTransformation(g_XMOne, XMVectorZero(), Neuron::YawRotation(_yawRadians), _feet);
}

RunnerAnimator::RunnerAnimator(const RunnerRig& _rig)
  : m_rig(&_rig)
{
  Evaluate();
}

void RunnerAnimator::Update(float _deltaSeconds, const RunnerStance& _stance)
{
  const float deltaSeconds = std::isfinite(_deltaSeconds) ? std::clamp(_deltaSeconds, 0.0f, MAX_UPDATE_SECONDS) : 0.0f;

  float movedMeters = 0.0f;
  if (m_hasStance)
  {
    const XMVECTOR moved = XMVectorSetY(XMVectorSubtract(XMLoadFloat3(&_stance.feet), XMLoadFloat3(&m_feet)), 0.0f);
    const float meters = XMVectorGetX(XMVector3Length(moved));
    movedMeters = meters <= TELEPORT_METERS ? meters : 0.0f;
  }
  m_feet = _stance.feet;
  m_yawRadians = _stance.yawRadians;
  m_hasStance = true;

  if (m_dead)
  {
    m_sinceDeathSeconds += deltaSeconds;
    Evaluate();
    return;
  }

  if (deltaSeconds > 0.0f)
  {
    m_metersPerSecond += (movedMeters / deltaSeconds - m_metersPerSecond) * std::min(1.0f, deltaSeconds / SPEED_SMOOTHING_SECONDS);
  }
  m_run = Toward(m_run, m_metersPerSecond > RUN_ABOVE_METERS_PER_SECOND ? 1.0f : 0.0f, deltaSeconds / RUN_FADE_SECONDS);

  m_idleSeconds = std::fmod(m_idleSeconds + deltaSeconds, LengthSeconds(m_rig->Clip(RunnerClip::Idle)));
  // The stride follows the ground covered: one cycle of Run for every stretch its feet were planted for.
  const float strideMeters = RUNNER_METERS_PER_SECOND * LengthSeconds(m_rig->Clip(RunnerClip::Run));
  m_stridePhase += movedMeters / strideMeters;
  m_stridePhase -= std::floor(m_stridePhase);

  // The server says how far a blow is wound up, and the arm is where that puts it: the blow lands when
  // the clip says it does, however long this runner takes to wind up. Once it has landed the server
  // says nothing more, and the arm comes back in its own time.
  const float windUp = std::isfinite(_stance.windUp) ? std::clamp(_stance.windUp, 0.0f, 1.0f) : 0.0f;
  if (windUp > 0.0f)
  {
    m_strikeSeconds = windUp * RUNNER_STRIKE_LANDS_SECONDS;
  }
  else if (m_strikeSeconds > 0.0f)
  {
    m_strikeSeconds += deltaSeconds;
    if (m_strikeSeconds >= LengthSeconds(m_rig->Clip(RunnerClip::Strike)))
    {
      m_strikeSeconds = 0.0f;
    }
  }
  m_strike = Toward(m_strike, m_strikeSeconds > 0.0f ? 1.0f : 0.0f, deltaSeconds / STRIKE_FADE_SECONDS);

  m_jolt.Advance(deltaSeconds);
  if (m_sinceHitSeconds >= 0.0f)
  {
    m_sinceHitSeconds += deltaSeconds;
    if (m_sinceHitSeconds >= LengthSeconds(m_rig->Clip(RunnerClip::Flinch)))
    {
      m_sinceHitSeconds = -1.0f;
    }
  }

  Evaluate();
}

void RunnerAnimator::Hit() noexcept
{
  if (!m_dead)
  {
    m_sinceHitSeconds = 0.0f;
  }
}

void XM_CALLCONV RunnerAnimator::Jolt(FXMVECTOR _point, FXMVECTOR _direction, const JoltSize& _size) noexcept
{
  if (!m_dead)
  {
    m_jolt.Strike(XMLoadFloat3(&m_feet), _point, _direction, _size);
  }
}

void RunnerAnimator::Kill()
{
  if (m_dead)
  {
    return;
  }
  m_fallFrom = m_pose;
  m_sinceDeathSeconds = 0.0f;
  m_dead = true;
  Evaluate();
}

void RunnerAnimator::FellLongAgo()
{
  Kill();
  m_sinceDeathSeconds = BODY_BREAKS_AFTER_SECONDS + BODY_BREAKS_FOR_SECONDS;
}

void RunnerAnimator::Revive()
{
  m_jolt.Rest();
  m_metersPerSecond = 0.0f;
  m_idleSeconds = 0.0f;
  m_stridePhase = 0.0f;
  m_run = 0.0f;
  m_strikeSeconds = 0.0f;
  m_strike = 0.0f;
  m_sinceHitSeconds = -1.0f;
  m_sinceDeathSeconds = 0.0f;
  m_hasStance = false;
  m_dead = false;
  Evaluate();
}

void XM_CALLCONV RunnerAnimator::Palette(FXMMATRIX _modelToWorld, std::vector<XMFLOAT4X4>& _outPalette) const
{
  Neuron::ComputeSkinPalette(m_rig->Mesh(), m_boneToModel, _modelToWorld, _outPalette);
}

void RunnerAnimator::Evaluate()
{
  const Neuron::CmoMesh& mesh = m_rig->Mesh();
  if (m_dead)
  {
    // Death is keyed from the first moment of Run, and the body may have been anywhere: the first
    // moments are blended in from where it was.
    const Neuron::CmoClip& death = m_rig->Clip(RunnerClip::Death);
    Neuron::SampleClip(mesh, death, death.startSeconds + m_sinceDeathSeconds, false, m_scratch);
    Neuron::BlendPoses(m_fallFrom, m_scratch, Neuron::SmoothStep(m_sinceDeathSeconds / DEATH_FADE_SECONDS), m_pose);
    Neuron::ComputeBoneMatrices(mesh, m_pose, m_boneToModel);
    return;
  }

  const Neuron::CmoClip& idle = m_rig->Clip(RunnerClip::Idle);
  const Neuron::CmoClip& run = m_rig->Clip(RunnerClip::Run);
  Neuron::SampleClip(mesh, idle, idle.startSeconds + m_idleSeconds, true, m_pose);
  if (m_run > 0.0f)
  {
    Neuron::SampleClip(mesh, run, run.startSeconds + m_stridePhase * LengthSeconds(run), true, m_scratch);
    Neuron::BlendPoses(m_pose, m_scratch, Neuron::SmoothStep(m_run), m_blended);
    m_pose.swap(m_blended);
  }
  if (m_strike > 0.0f)
  {
    const Neuron::CmoClip& strike = m_rig->Clip(RunnerClip::Strike);
    Neuron::SampleClip(mesh, strike, strike.startSeconds + m_strikeSeconds, false, m_scratch);
    Neuron::BlendPoses(m_pose, m_scratch, Neuron::SmoothStep(m_strike), m_blended);
    m_pose.swap(m_blended);
  }
  if (m_sinceHitSeconds >= 0.0f)
  {
    // Flinch starts and ends as Run does, which is not where the body need be: it comes in and goes out again over its length.
    const Neuron::CmoClip& flinch = m_rig->Clip(RunnerClip::Flinch);
    const float through = m_sinceHitSeconds / LengthSeconds(flinch);
    Neuron::SampleClip(mesh, flinch, flinch.startSeconds + m_sinceHitSeconds, false, m_scratch);
    Neuron::BlendPoses(m_pose, m_scratch, Neuron::SmoothStep(1.0f - std::abs(2.0f * through - 1.0f)), m_blended);
    m_pose.swap(m_blended);
  }
  // The bone all others hang from stands on the ground under the body, so a turn of it knocks the body over its feet.
  const std::size_t root = mesh.boneOrder.front();
  XMStoreFloat4(&m_pose[root].rotation,
                XMQuaternionNormalize(XMQuaternionMultiply(XMLoadFloat4(&m_pose[root].rotation), m_jolt.Turn(m_yawRadians))));
  Neuron::ComputeBoneMatrices(mesh, m_pose, m_boneToModel);
}

} // namespace Game
