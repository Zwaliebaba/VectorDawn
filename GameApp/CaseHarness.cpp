#include "pch.h"

#include "CaseHarness.h"

#include "SiteMesh.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr float LONG_AGO_SECONDS = 10.0f;
// A light that is out keeps this much of its color, as a dark pane does.
constexpr float LIGHT_OUT_SCALE = 0.15f;
// The way up goes around the carrier and not through it: this far out of the straight way, and as much again for half a turn.
constexpr float LIFT_BULGE_METERS = 0.35f;
// Below this much of a turn there is no doubt which way around is the shorter one.
constexpr float SIDE_IS_CLEAR_RADIANS = 2.4f;

// The harness, in the soldier model as it was made. The pack on the soldier's back ends at 0.29 m behind it, and a held case
// starts at 0.33 m.
constexpr XMFLOAT3 CLAW_HINGE_METERS{0.0f, 1.600f, -0.310f};

struct Bar
{
  XMFLOAT3 least;
  XMFLOAT3 most;
  float chamferMeters;
  HarnessBone bone;
};

constexpr Bar DARK_BARS[] = {
  // The rail down the pack, and the foot that carries it.
  {{-0.060f, 1.200f, -0.312f}, {0.060f, 1.620f, -0.270f}, 0.010f, HarnessBone::Rail},
  {{-0.130f, 1.225f, -0.305f}, {0.130f, 1.325f, -0.265f}, 0.014f, HarnessBone::Rail},
  // The tongue that runs in it, long enough to stay in the rail when the latch is all the way up.
  {{-0.034f, 1.215f, -0.328f}, {0.034f, 1.610f, -0.306f}, 0.006f, HarnessBone::Carriage}};

constexpr Bar ARMOR_BARS[] = {
  // The beam over the back edge of the case, and an arm and a claw on each side of the handle.
  {{-0.265f, 1.582f, -0.352f}, {0.265f, 1.628f, -0.300f}, 0.012f, HarnessBone::Claws},
  {{-0.255f, 1.580f, -0.618f}, {-0.185f, 1.612f, -0.330f}, 0.010f, HarnessBone::Claws},
  {{0.185f, 1.580f, -0.618f}, {0.255f, 1.612f, -0.330f}, 0.010f, HarnessBone::Claws},
  {{-0.255f, 1.450f, -0.618f}, {-0.185f, 1.612f, -0.584f}, 0.010f, HarnessBone::Claws},
  {{0.185f, 1.450f, -0.618f}, {0.255f, 1.612f, -0.584f}, 0.010f, HarnessBone::Claws}};

constexpr Bar LIGHT_BARS[] = {
  // A thin line down the outside of each claw and on along the top of its arm.
  {{-0.232f, 1.470f, -0.624f}, {-0.208f, 1.600f, -0.612f}, 0.003f, HarnessBone::Claws},
  {{0.208f, 1.470f, -0.624f}, {0.232f, 1.600f, -0.612f}, 0.003f, HarnessBone::Claws},
  {{-0.232f, 1.606f, -0.600f}, {-0.208f, 1.618f, -0.400f}, 0.003f, HarnessBone::Claws},
  {{0.208f, 1.606f, -0.600f}, {0.232f, 1.618f, -0.400f}, 0.003f, HarnessBone::Claws}};

// One flat face of three or four corners, turned to look along `_normal`.
void AddFace(Neuron::SkinnedMeshData& _data, HarnessBone _bone, const std::array<XMFLOAT3, 4>& _corners, std::size_t _count,
             const XMFLOAT3& _outward)
{
  const XMVECTOR first = XMLoadFloat3(&_corners[0]);
  const XMVECTOR across =
    XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&_corners[1]), first), XMVectorSubtract(XMLoadFloat3(&_corners[2]), first));
  // Clockwise seen from the front is where this cross product looks at the viewer.
  const bool isTurned = XMVectorGetX(XMVector3Dot(across, XMLoadFloat3(&_outward))) < 0.0f;
  XMFLOAT3 normal;
  XMStoreFloat3(&normal, XMVector3Normalize(isTurned ? XMVectorNegate(across) : across));
  const auto base = static_cast<std::uint16_t>(_data.vertices.size());
  for (std::size_t corner = 0; corner < _count; ++corner)
  {
    Neuron::SkinnedVertex vertex{.position = _corners[corner], .normal = normal};
    vertex.bones[0] = std::to_underlying(_bone);
    vertex.weights[0] = 1.0f;
    _data.vertices.push_back(vertex);
  }
  for (std::size_t corner = 2; corner < _count; ++corner)
  {
    const auto one = static_cast<std::uint16_t>(base + corner - 1);
    const auto two = static_cast<std::uint16_t>(base + corner);
    _data.indices.push_back(base);
    _data.indices.push_back(isTurned ? two : one);
    _data.indices.push_back(isTurned ? one : two);
  }
}

// A bar with every edge cut off once at 45 degrees, as the style guide has it: six faces, twelve edges, eight corners.
void AddBar(Neuron::SkinnedMeshData& _data, const Bar& _bar)
{
  const std::array<float, 3> least{_bar.least.x, _bar.least.y, _bar.least.z};
  const std::array<float, 3> most{_bar.most.x, _bar.most.y, _bar.most.z};
  // The point of the corner toward `_signs` that lies on the face across `_axis`.
  const auto pointOf = [&](const std::array<float, 3>& _signs, std::size_t _axis)
  {
    std::array<float, 3> at{};
    for (std::size_t axis = 0; axis < at.size(); ++axis)
    {
      at[axis] = (_signs[axis] < 0.0f ? least[axis] : most[axis]) - (axis == _axis ? 0.0f : _signs[axis] * _bar.chamferMeters);
    }
    return XMFLOAT3{at[0], at[1], at[2]};
  };
  constexpr std::array SIDES{-1.0f, 1.0f};
  for (std::size_t axis = 0; axis < 3; ++axis)
  {
    const std::size_t next = (axis + 1) % 3;
    const std::size_t last = (axis + 2) % 3;
    for (const float side : SIDES)
    {
      const auto cornerOf = [&](float _next, float _last)
      {
        std::array<float, 3> signs{};
        signs[axis] = side;
        signs[next] = _next;
        signs[last] = _last;
        return signs;
      };
      const std::array<float, 3> facing = cornerOf(0.0f, 0.0f);
      AddFace(_data, _bar.bone,
              {pointOf(cornerOf(-1.0f, -1.0f), axis), pointOf(cornerOf(1.0f, -1.0f), axis), pointOf(cornerOf(1.0f, 1.0f), axis),
               pointOf(cornerOf(-1.0f, 1.0f), axis)},
              4, {facing[0], facing[1], facing[2]});
      // The cut between this face and the one across the next axis.
      for (const float other : SIDES)
      {
        const std::array<float, 3> edge = cornerOf(other, 0.0f);
        AddFace(_data, _bar.bone,
                {pointOf(cornerOf(other, -1.0f), axis), pointOf(cornerOf(other, 1.0f), axis), pointOf(cornerOf(other, 1.0f), next),
                 pointOf(cornerOf(other, -1.0f), next)},
                4, {edge[0], edge[1], edge[2]});
      }
    }
  }
  for (const float x : SIDES)
  {
    for (const float y : SIDES)
    {
      for (const float z : SIDES)
      {
        const std::array<float, 3> signs{x, y, z};
        AddFace(_data, _bar.bone, {pointOf(signs, 0), pointOf(signs, 1), pointOf(signs, 2), XMFLOAT3{}}, 3, {x, y, z});
      }
    }
  }
}

// A material of the soldier by its name, or a plain dark one.
[[nodiscard]] Neuron::SkinnedMaterial MaterialOf(const Neuron::CmoMesh& _mesh, std::wstring_view _name) noexcept
{
  const auto found = std::ranges::find(_mesh.materials, _name, &Neuron::CmoMaterial::name);
  if (found == _mesh.materials.end())
  {
    return {.diffuse = {0.05f, 0.06f, 0.07f}};
  }
  return {.diffuse = {found->diffuse[0], found->diffuse[1], found->diffuse[2]},
          .specularPower = found->specularPower,
          .specular = {found->specular[0], found->specular[1], found->specular[2]},
          .emissive = {found->emissive[0], found->emissive[1], found->emissive[2]}};
}

// An angle from minus half a turn to half a turn.
[[nodiscard]] float Wrapped(float _radians) noexcept
{
  return std::remainder(_radians, XM_2PI);
}

// The yaw a turn gives to what faced +Z.
[[nodiscard]] float XM_CALLCONV YawOf(FXMVECTOR _rotation) noexcept
{
  const XMVECTOR facing = XMVector3Rotate(g_XMIdentityR2, _rotation);
  return std::atan2(XMVectorGetX(facing), XMVectorGetZ(facing));
}

// The case is the same from the front and from behind: of the two turns that look alike, the one nearer to `_near`.
[[nodiscard]] XMVECTOR XM_CALLCONV NearerTurn(FXMVECTOR _rotation, FXMVECTOR _near) noexcept
{
  const XMVECTOR other = XMQuaternionMultiply(Neuron::YawRotation(XM_PI), _rotation);
  return std::abs(XMVectorGetX(XMQuaternionDot(_rotation, _near))) >= std::abs(XMVectorGetX(XMQuaternionDot(other, _near))) ? _rotation
                                                                                                                            : other;
}

[[nodiscard]] XMMATRIX XM_CALLCONV LatchRun(const SoldierRig& _rig, FXMMATRIX _chestToModel) noexcept
{
  const XMMATRIX fromBind = XMLoadFloat4x4(&_rig.Soldier().bones[_rig.Chest()].inverseBind);
  return XMMatrixMultiply(XMMatrixTranslation(0.0f, LatchRunMeters(_chestToModel), 0.0f), XMMatrixMultiply(fromBind, _chestToModel));
}

} // namespace

Neuron::SkinnedMeshData MakeCaseHarnessMesh(const SoldierRig& _rig)
{
  Neuron::SkinnedMeshData data;
  data.boneCount = static_cast<std::uint32_t>(HARNESS_BONE_COUNT);
  const auto add = [&](std::span<const Bar> _bars, std::wstring_view _material)
  {
    const auto first = static_cast<std::uint32_t>(data.indices.size());
    for (const Bar& bar : _bars)
    {
      AddBar(data, bar);
    }
    data.parts.push_back({.firstIndex = first,
                          .indexCount = static_cast<std::uint32_t>(data.indices.size()) - first,
                          .material = MaterialOf(_rig.Soldier(), _material)});
  };
  add(DARK_BARS, L"Black");
  add(ARMOR_BARS, L"ArmorDark");
  add(LIGHT_BARS, L"Glow");
  return data;
}

std::vector<Neuron::SkinnedMaterial> HarnessMaterials(std::span<const Neuron::SkinnedPart> _parts, bool _isHeld)
{
  std::vector<Neuron::SkinnedMaterial> materials;
  materials.reserve(_parts.size());
  std::ranges::transform(_parts, std::back_inserter(materials), &Neuron::SkinnedPart::material);
  if (!_isHeld && materials.size() > HARNESS_LIGHT_PART)
  {
    Neuron::SkinnedMaterial& light = materials[HARNESS_LIGHT_PART];
    light.emissive = {};
    XMStoreFloat3(&light.diffuse, XMVectorScale(XMLoadFloat3(&light.diffuse), LIGHT_OUT_SCALE));
  }
  return materials;
}

float XM_CALLCONV LatchRunMeters(FXMMATRIX _chestToModel) noexcept
{
  // Leaning back takes the top of the chest behind it, whichever way a stance has turned the chest.
  const float leanRadians = std::asin(std::clamp(-XMVectorGetZ(XMVector3Normalize(_chestToModel.r[1])), -1.0f, 1.0f));
  return LATCH_RUN_METERS * Neuron::SmoothStep((leanRadians - LATCH_RUNS_FROM_RADIANS) / (LATCH_RUNS_TO_RADIANS - LATCH_RUNS_FROM_RADIANS));
}

XMMATRIX XM_CALLCONV CaseOnLatch(const SoldierRig& _rig, FXMMATRIX _chestToModel) noexcept
{
  return XMMatrixMultiply(XMMatrixTranslation(CASE_ON_BACK_METERS.x, CASE_ON_BACK_METERS.y - CASE_HALF_METERS.y, CASE_ON_BACK_METERS.z),
                          LatchRun(_rig, _chestToModel));
}

void XM_CALLCONV CaseHarness::Update(FXMMATRIX _modelToWorld, float _deltaSeconds, const OrderBoard& _board, const Arena& _arena,
                                     const SoldierAnimator* _carrier) noexcept
{
  const bool isOut = _carrier != nullptr && FindOrderCase(_arena, _board) != nullptr;
  if (!isOut)
  {
    m_isShown = false;
    m_state = CaseState::None;
    return;
  }
  const float deltaSeconds = std::isfinite(_deltaSeconds) ? std::clamp(_deltaSeconds, 0.0f, MAX_UPDATE_SECONDS) : 0.0f;

  const XMMATRIX chestToModel = XMLoadFloat4x4(&_carrier->BoneToModel()[m_rig->Chest()]);
  Place latch;
  {
    XMVECTOR ignoredScale;
    XMVECTOR rotation;
    XMVECTOR foot;
    // Turns and moves only, so it always comes apart.
    (void)XMMatrixDecompose(&ignoredScale, &rotation, &foot, XMMatrixMultiply(CaseOnLatch(*m_rig, chestToModel), _modelToWorld));
    XMStoreFloat3(&latch.footMeters, foot);
    XMStoreFloat4(&latch.rotation, rotation);
  }

  const bool wasSeen = m_isShown && m_site == _board.active.site;
  if (!wasSeen || m_state != _board.caseState)
  {
    const float flightMeters =
      XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&m_place.footMeters), XMLoadFloat3(&latch.footMeters))));
    const bool moves = wasSeen && flightMeters <= CASE_FLIES_AT_MOST_METERS &&
                       (_board.caseState == CaseState::Carried || (_board.caseState == CaseState::Down && m_state == CaseState::Carried));
    m_from = m_place;
    m_landingYawRadians = _board.caseState == CaseState::Down && wasSeen ? YawOf(XMLoadFloat4(&latch.rotation)) : 0.0f;
    m_side = 0.0f; // not chosen yet
    m_sinceChangeSeconds = moves ? 0.0f : LONG_AGO_SECONDS;
    m_open = moves ? m_open : 0.0f;
    m_state = _board.caseState;
    m_site = _board.active.site;
    m_isShown = true;
  }
  else
  {
    m_sinceChangeSeconds = std::min(m_sinceChangeSeconds + deltaSeconds, LONG_AGO_SECONDS);
  }

  const bool isCarried = m_state == CaseState::Carried;
  const bool isOnItsWay = m_sinceChangeSeconds < (isCarried ? CASE_LIFT_SECONDS - CLAWS_TURN_SECONDS : CASE_LOWER_SECONDS);
  m_open = std::clamp(m_open + (isOnItsWay ? deltaSeconds : -deltaSeconds) / CLAWS_TURN_SECONDS, 0.0f, 1.0f);
  if (isCarried)
  {
    Lift(_modelToWorld.r[3], latch, m_sinceChangeSeconds / CASE_LIFT_SECONDS);
  }
  else
  {
    Lower(PlaceOnGround(_board, _arena), m_sinceChangeSeconds / CASE_LOWER_SECONDS);
  }
  XMStoreFloat4x4(&m_caseToWorld, XMMatrixAffineTransformation(g_XMOne, XMVectorZero(), XMLoadFloat4(&m_place.rotation),
                                                               XMLoadFloat3(&m_place.footMeters)));

  const XMMATRIX fromBind = XMLoadFloat4x4(&m_rig->Soldier().bones[m_rig->Chest()].inverseBind);
  XMStoreFloat4x4(&m_palette[std::to_underlying(HarnessBone::Rail)],
                  XMMatrixMultiply(XMMatrixMultiply(fromBind, chestToModel), _modelToWorld));
  const XMVECTOR hinge = XMLoadFloat3(&CLAW_HINGE_METERS);
  // Open, the claws stand up behind the head and leave the way to the rail free.
  const XMMATRIX open = XMMatrixMultiply(
    XMMatrixTranslationFromVector(XMVectorNegate(hinge)),
    XMMatrixMultiply(XMMatrixRotationX(Neuron::SmoothStep(m_open) * CLAWS_OPEN_RADIANS), XMMatrixTranslationFromVector(hinge)));
  const XMMATRIX carriage = XMMatrixMultiply(LatchRun(*m_rig, chestToModel), _modelToWorld);
  XMStoreFloat4x4(&m_palette[std::to_underlying(HarnessBone::Carriage)], carriage);
  XMStoreFloat4x4(&m_palette[std::to_underlying(HarnessBone::Claws)], XMMatrixMultiply(open, carriage));
}

CaseHarness::Place CaseHarness::PlaceOnGround(const OrderBoard& _board, const Arena& _arena) const noexcept
{
  Place place;
  if (_board.caseState == CaseState::Down)
  {
    place.footMeters = {_board.caseXMeters, _arena.GroundMeters(_board.caseXMeters, _board.caseZMeters), _board.caseZMeters};
    XMStoreFloat4(&place.rotation, Neuron::YawRotation(m_landingYawRadians));
    return place;
  }
  const SitePlacement& piece = *FindOrderCase(_arena, _board);
  place.footMeters = {piece.xMeters, piece.baseMeters, piece.zMeters};
  XMStoreFloat4(&place.rotation, Neuron::YawRotation(static_cast<float>(piece.quarterTurns) * XM_PIDIV2));
  return place;
}

void XM_CALLCONV CaseHarness::Lift(FXMVECTOR _feet, const Place& _latch, float _amount) noexcept
{
  if (_amount >= 1.0f)
  {
    m_place = _latch;
    return;
  }
  // Around the carrier as it stands now: the turn and the distance first and the height last, so that the case is behind the
  // rifle before it is as high.
  const float amount = std::max(_amount, 0.0f);
  const float around = 1.0f - (1.0f - amount) * (1.0f - amount);
  const float up = amount * amount * amount * (4.0f - 3.0f * amount); // it arrives without speed
  const XMVECTOR from = XMVectorSubtract(XMLoadFloat3(&m_from.footMeters), _feet);
  const XMVECTOR to = XMVectorSubtract(XMLoadFloat3(&_latch.footMeters), _feet);
  const float fromMeters = std::hypot(XMVectorGetX(from), XMVectorGetZ(from));
  const float toMeters = std::hypot(XMVectorGetX(to), XMVectorGetZ(to));
  const float toRadians = std::atan2(XMVectorGetX(to), XMVectorGetZ(to));
  const float fromRadians = fromMeters > 0.0f ? std::atan2(XMVectorGetX(from), XMVectorGetZ(from)) : toRadians;
  float turn = Wrapped(toRadians - fromRadians);
  if (m_side == 0.0f)
  {
    // From before the carrier either way is as long, and the rifle is at its right: seen from above, the left is the way
    // that turns against the clock.
    m_side = std::abs(turn) > SIDE_IS_CLEAR_RADIANS || turn < 0.0f ? -1.0f : 1.0f;
  }
  if (turn * m_side < 0.0f && std::abs(turn) > XM_PIDIV2)
  {
    turn += m_side * XM_2PI; // the carrier turned meanwhile: the case goes on the way it went
  }
  const float bulge = std::sin(amount * XM_PI) * LIFT_BULGE_METERS * (1.0f + std::abs(turn) / XM_PI);
  const float meters = std::lerp(fromMeters, toMeters, around) + bulge;
  const float radians = fromRadians + turn * around;
  XMStoreFloat3(&m_place.footMeters,
                XMVectorAdd(_feet, XMVectorSet(std::sin(radians) * meters, std::lerp(XMVectorGetY(from), XMVectorGetY(to), up),
                                               std::cos(radians) * meters, 0.0f)));
  const XMVECTOR start = XMLoadFloat4(&m_from.rotation);
  XMStoreFloat4(&m_place.rotation,
                XMQuaternionNormalize(XMQuaternionSlerp(start, NearerTurn(XMLoadFloat4(&_latch.rotation), start), around)));
}

void CaseHarness::Lower(const Place& _ground, float _amount) noexcept
{
  if (_amount >= 1.0f)
  {
    m_place = _ground;
    return;
  }
  const float amount = std::max(_amount, 0.0f);
  // It falls: slow at first, and level with the ground by the time it is there.
  const XMVECTOR from = XMLoadFloat3(&m_from.footMeters);
  const XMVECTOR to = XMLoadFloat3(&_ground.footMeters);
  XMStoreFloat3(&m_place.footMeters,
                XMVectorSetY(XMVectorLerp(from, to, amount), std::lerp(m_from.footMeters.y, _ground.footMeters.y, amount * amount)));
  const XMVECTOR start = XMLoadFloat4(&m_from.rotation);
  XMStoreFloat4(&m_place.rotation, XMQuaternionNormalize(XMQuaternionSlerp(start, NearerTurn(XMLoadFloat4(&_ground.rotation), start),
                                                                           Neuron::SmoothStep(amount))));
}

} // namespace Game
