#include "pch.h"

#include "CombatEffects.h"

#include "BodyKind.h"
#include "EffectShape.h"
#include "SoldierShape.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <ranges>

using namespace DirectX;

namespace Game
{

namespace
{

// The colors of the fight's lights, in linear light, taken from the concept art
// (Design/Art/EnvironmentConcept01.png). The player's own are the lime green its side glows in and
// everyone else's are the red of the towers on the far hill, so a bolt says at a glance whether it is
// one to get out of the way of. A shield answers in the cyan of the hologram, whoever's it is, and
// plating throws sparks in the amber of the ground lamps.
constexpr XMVECTORF32 OWN_LIGHT = {{{0.45f, 1.0f, 0.12f, 1.0f}}};
constexpr XMVECTORF32 HOSTILE_LIGHT = {{{1.0f, 0.12f, 0.08f, 1.0f}}};
constexpr XMVECTORF32 CORE_LIGHT = {{{1.0f, 0.95f, 0.9f, 1.0f}}};
constexpr XMVECTORF32 SLUG_LIGHT = {{{1.0f, 0.8f, 0.45f, 1.0f}}};
constexpr XMVECTORF32 SHIELD_LIGHT = {{{0.25f, 0.85f, 1.0f, 1.0f}}};
constexpr XMVECTORF32 PLATING_LIGHT = {{{1.0f, 0.7f, 0.25f, 1.0f}}};

// How bright each light is, and how much of what is behind it it covers. A bolt covers nearly all, so
// that it is its own color against a bright sky and not the sky's with a tint; a streak covers little.
constexpr float BOLT_BRIGHTNESS = 1.6f;
constexpr float BOLT_COVER = 0.9f;
constexpr float BOLT_CORE_BRIGHTNESS = 1.3f;
constexpr float TRACER_BRIGHTNESS = 1.2f;
constexpr float TRACER_COVER = 0.3f;
constexpr float FLASH_BRIGHTNESS = 2.2f;
constexpr float FLASH_COVER = 0.6f;
constexpr float IMPACT_BRIGHTNESS = 1.8f;
constexpr float IMPACT_COVER = 0.6f;
constexpr float DASH_BRIGHTNESS = 0.45f;
constexpr float DASH_COVER = 0.15f;

// The textured look (ADR-027). A glow covers almost nothing: it is light around a thing, not the thing.
constexpr float GLOW_COVER = 0.08f;
constexpr float BOLT_GLOW_BRIGHTNESS = 0.8f;
constexpr float BOLT_GLOW_METERS = 0.55f;
constexpr float FLASH_FRONT_METERS = 0.30f;
constexpr float FLASH_SIDE_HALF_WIDTH_METERS = 0.24f;
constexpr float FLASH_GLOW_BRIGHTNESS = 0.6f;
constexpr float FLASH_GLOW_METERS = 0.7f;
constexpr float IMPACT_GLOW_BRIGHTNESS = 0.9f;
constexpr float IMPACT_GLOW_METERS = 0.4f;
constexpr float DASH_GLOW_BRIGHTNESS = 0.7f;
constexpr float DASH_GLOW_METERS = 1.2f;
// A sheet on a surface is drawn this far off it, toward the shooter, so that the surface does not cut it in half.
constexpr float SHEET_LIFT_METERS = 0.05f;

// How far along a bolt, from its tail, it is widest.
constexpr float BOLT_WAIST = 0.85f;
constexpr float BOLT_CORE_WAIST = 0.6f;
constexpr float FLASH_RADIUS_METERS = 0.07f;
constexpr float FLASH_SIDE_METERS = 0.22f;
constexpr float SPARK_RADIUS_METERS = 0.025f;
constexpr std::uint32_t PLATING_SPARKS = 6;
constexpr std::uint32_t SHIELD_BREAK_SHARDS = 8;
constexpr std::uint32_t SURFACE_SPARKS = 4;
// A muzzle further than this from where the shot starts is not that shot's muzzle.
constexpr float MUZZLE_REACH_METERS = 2.0f;
// Each impact's sparks are turned by this much from the one before: the golden angle, which never repeats.
constexpr float IMPACT_TURN_RADIANS = 2.399963f;
// A shield that shows this much more than it did is refilling.
constexpr float SHIELD_REFILL_POINTS = 0.5f;
constexpr float SHORTEST_METERS = 1.0e-3f;

// A color as a light: that bright, covering that much of what is behind it.
[[nodiscard]] XMVECTOR XM_CALLCONV Lit(FXMVECTOR _color, float _brightness, float _cover) noexcept
{
  return XMVectorSetW(XMVectorScale(_color, _brightness), _cover);
}

[[nodiscard]] XMVECTOR XM_CALLCONV SideLight(bool _hostile) noexcept
{
  return _hostile ? HOSTILE_LIGHT.v : OWN_LIGHT.v;
}

// A point on a bolt's flight. The first stretch leans toward the muzzle the bolt was drawn leaving.
[[nodiscard]] XMVECTOR XM_CALLCONV PointAlong(const CombatEffects::Bolt& _bolt, float _meters) noexcept
{
  const XMVECTOR onLine = XMVectorAdd(XMLoadFloat3(&_bolt.origin), XMVectorScale(XMLoadFloat3(&_bolt.direction), _meters));
  const float lean = std::max(0.0f, 1.0f - _meters / BOLT_JOIN_METERS);
  return XMVectorAdd(onLine, XMVectorScale(XMLoadFloat3(&_bolt.muzzleOffset), lean));
}

// How far a shot gets from a point, up to `_reachMeters`, before it meets somebody who is standing, as
// drawn. The body and the head are the boxes the server tests.
[[nodiscard]] std::optional<float> XM_CALLCONV MeetsMeters(FXMVECTOR _from, FXMVECTOR _direction, float _reachMeters, SoldierId _shooter,
                                                           std::span<const SoldierView> _soldiers) noexcept
{
  std::optional<float> nearest;
  for (const SoldierView& soldier : _soldiers)
  {
    if (soldier.id == _shooter || !(soldier.platingPoints > 0.0f))
    {
      continue;
    }
    const XMVECTOR feet = XMLoadFloat3(&soldier.feet);
    const Box body = BodyOf(soldier.kind, feet);
    for (const Box& box : {body, HeadOf(soldier.kind, feet).value_or(body)})
    {
      if (const std::optional<float> meters = RayBoxMeters(_from, _direction, nearest.value_or(_reachMeters), box); meters.has_value())
      {
        nearest = meters;
      }
    }
  }
  return nearest;
}

// Add to a list that holds no more than `_most`: the oldest goes to make room.
template <typename T> void Keep(std::vector<T>& _list, std::size_t _most, const T& _added)
{
  if (_list.size() >= _most)
  {
    _list.erase(_list.begin());
  }
  _list.push_back(_added);
}

// Age everything in a list by a frame and drop what has outlived `_seconds`.
template <typename T> void Age(std::vector<T>& _list, float _deltaSeconds, float _seconds)
{
  for (T& item : _list)
  {
    item.ageSeconds += _deltaSeconds;
  }
  std::erase_if(_list, [_seconds](const T& _item) { return !(_item.ageSeconds < _seconds); });
}

[[nodiscard]] constexpr float SecondsOf(ImpactKind _kind) noexcept
{
  switch (_kind)
  {
  case ImpactKind::Shield:
    return SHIELD_IMPACT_SECONDS;
  case ImpactKind::Plating:
    return PLATING_IMPACT_SECONDS;
  case ImpactKind::ShieldBreak:
    return SHIELD_BREAK_SECONDS;
  case ImpactKind::Surface:
    return SURFACE_IMPACT_SECONDS;
  }
  return 0.0f;
}

// Sparks thrown from a point, spread around the way `_away`, each flying out and burning down as `_spent`
// goes from 0 to 1. `_spread` is how far they lean from `_away`, in radians; a quarter turn throws them flat.
void XM_CALLCONV AppendSparks(std::vector<Neuron::EffectVertex>& _out, FXMVECTOR _position, FXMVECTOR _away, FXMVECTOR _light,
                              std::uint32_t _count, float _lengthMeters, float _spreadRadians, float _turnRadians, float _spent)
{
  const XMVECTOR side = XMVector3Normalize(XMVector3Orthogonal(_away));
  const XMVECTOR up = XMVector3Cross(_away, side);
  const XMVECTOR dark = XMVectorZero();
  for (std::uint32_t spark = 0; spark < _count; ++spark)
  {
    float aroundSine = 0.0f;
    float aroundCosine = 1.0f;
    XMScalarSinCos(&aroundSine, &aroundCosine, _turnRadians + XM_2PI * static_cast<float>(spark) / static_cast<float>(_count));
    // Every other spark leans half as far, so that they do not all lie on one cone.
    float leanSine = 0.0f;
    float leanCosine = 1.0f;
    XMScalarSinCos(&leanSine, &leanCosine, spark % 2 == 0 ? _spreadRadians : _spreadRadians * 0.5f);
    const XMVECTOR around = XMVectorAdd(XMVectorScale(side, aroundCosine), XMVectorScale(up, aroundSine));
    const XMVECTOR flight = XMVectorAdd(XMVectorScale(_away, leanCosine), XMVectorScale(around, leanSine));
    const XMVECTOR tail = XMVectorAdd(_position, XMVectorScale(flight, _lengthMeters * _spent * 0.6f));
    const XMVECTOR head = XMVectorAdd(_position, XMVectorScale(flight, _lengthMeters * (0.15f + 0.85f * _spent)));
    AppendSpindle(_out, tail, head, dark, _light, SPARK_RADIUS_METERS, 0.7f);
  }
}

void AppendBolt(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Bolt& _bolt)
{
  const XMVECTOR head = PointAlong(_bolt, _bolt.drawnMeters);
  const XMVECTOR tail = PointAlong(_bolt, std::max(0.0f, _bolt.drawnMeters - BOLT_LENGTH_METERS));
  // The tail fades to nothing, and the head carries a core hot enough to read against a bright sky.
  AppendSpindle(_out, tail, head, XMVectorZero(), Lit(SideLight(_bolt.hostile), BOLT_BRIGHTNESS, BOLT_COVER), BOLT_RADIUS_METERS,
                BOLT_WAIST);
  const XMVECTOR coreTail = PointAlong(_bolt, std::max(0.0f, _bolt.drawnMeters - BOLT_CORE_LENGTH_METERS));
  const XMVECTOR coreLight = XMVectorLerp(SideLight(_bolt.hostile), CORE_LIGHT.v, 0.25f);
  AppendSpindle(_out, coreTail, head, XMVectorZero(), Lit(coreLight, BOLT_CORE_BRIGHTNESS, 1.0f), BOLT_CORE_RADIUS_METERS, BOLT_CORE_WAIST);
}

void AppendFlash(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Flash& _flash)
{
  const float left = 1.0f - _flash.ageSeconds / FLASH_SECONDS;
  const float size = 0.5f + 0.5f * left;
  const XMVECTOR position = XMLoadFloat3(&_flash.position);
  const XMVECTOR forward = XMLoadFloat3(&_flash.direction);
  const XMVECTOR side = XMVector3Normalize(XMVector3Orthogonal(forward));
  const XMVECTOR up = XMVector3Cross(forward, side);
  const XMVECTOR color =
    _flash.weapon == WeaponKind::PulseRifle ? XMVectorLerp(SideLight(_flash.hostile), CORE_LIGHT.v, 0.4f) : SLUG_LIGHT.v;
  const XMVECTOR light = Lit(color, FLASH_BRIGHTNESS * left, FLASH_COVER * left);
  const XMVECTOR dark = XMVectorZero();

  // A tongue out of the barrel and four short ones square to it.
  AppendSpindle(_out, position, XMVectorAdd(position, XMVectorScale(forward, FLASH_LENGTH_METERS * size)), light, dark,
                FLASH_RADIUS_METERS * size, 0.25f);
  const float sideMeters = FLASH_SIDE_METERS * size;
  AppendSpindle(_out, position, XMVectorAdd(position, XMVectorScale(side, sideMeters)), light, dark, FLASH_RADIUS_METERS * size * 0.5f,
                0.2f);
  AppendSpindle(_out, position, XMVectorSubtract(position, XMVectorScale(side, sideMeters)), light, dark, FLASH_RADIUS_METERS * size * 0.5f,
                0.2f);
  AppendSpindle(_out, position, XMVectorAdd(position, XMVectorScale(up, sideMeters)), light, dark, FLASH_RADIUS_METERS * size * 0.5f, 0.2f);
  AppendSpindle(_out, position, XMVectorSubtract(position, XMVectorScale(up, sideMeters)), light, dark, FLASH_RADIUS_METERS * size * 0.5f,
                0.2f);
}

void AppendImpact(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Impact& _impact)
{
  const float spent = std::clamp(_impact.ageSeconds / SecondsOf(_impact.kind), 0.0f, 1.0f);
  const float left = 1.0f - spent;
  const XMVECTOR position = XMLoadFloat3(&_impact.position);
  const XMVECTOR shot = XMLoadFloat3(&_impact.direction);
  const XMVECTOR back = XMVectorNegate(shot);
  const XMVECTOR dark = XMVectorZero();
  switch (_impact.kind)
  {
  case ImpactKind::Shield:
  {
    // The shield takes the shot on its surface: a ring spreads from the point, facing the shooter.
    const float radiusMeters = SHIELD_IMPACT_RADIUS_METERS * (0.25f + 0.75f * spent);
    AppendRing(_out, position, back, dark, Lit(SHIELD_LIGHT.v, IMPACT_BRIGHTNESS * left, IMPACT_COVER * left), radiusMeters * 0.55f,
               radiusMeters);
    break;
  }
  case ImpactKind::Plating:
    AppendSparks(_out, position, back, Lit(PLATING_LIGHT.v, IMPACT_BRIGHTNESS * left, IMPACT_COVER * left), PLATING_SPARKS,
                 PLATING_SPARK_METERS, 1.1f, _impact.turnRadians, spent);
    break;
  case ImpactKind::ShieldBreak:
  {
    const float radiusMeters = SHIELD_BREAK_RADIUS_METERS * (0.2f + 0.8f * spent);
    const XMVECTOR light = Lit(XMVectorLerp(SHIELD_LIGHT.v, CORE_LIGHT.v, 0.4f), IMPACT_BRIGHTNESS * left, IMPACT_COVER * left);
    AppendRing(_out, position, back, dark, light, radiusMeters * 0.8f, radiusMeters);
    AppendSparks(_out, position, back, light, SHIELD_BREAK_SHARDS, SHIELD_BREAK_RADIUS_METERS, XM_PIDIV2, _impact.turnRadians, spent);
    break;
  }
  case ImpactKind::Surface:
    AppendSparks(_out, position, back, Lit(SideLight(_impact.hostile), IMPACT_BRIGHTNESS * left, IMPACT_COVER * left), SURFACE_SPARKS,
                 SURFACE_SPARK_METERS, 1.2f, _impact.turnRadians, spent);
    break;
  }
}

// The same lights with textures (ADR-027). `_eye` is where they are seen from.

void XM_CALLCONV AppendTexturedBolt(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Bolt& _bolt, FXMVECTOR _eye)
{
  // The body stays the hard spindle it was. The glow is what is seen of a bolt that comes straight at the eye.
  AppendBolt(_out, _bolt);
  AppendFacingSheet(_out, PointAlong(_bolt, _bolt.drawnMeters), _eye, Lit(SideLight(_bolt.hostile), BOLT_GLOW_BRIGHTNESS, GLOW_COVER),
                    BOLT_GLOW_METERS, 0.0f, EffectTexture::Glow);
}

void XM_CALLCONV AppendTexturedFlash(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Flash& _flash, FXMVECTOR _eye)
{
  const float left = 1.0f - _flash.ageSeconds / FLASH_SECONDS;
  const float size = 0.5f + 0.5f * left;
  const XMVECTOR position = XMLoadFloat3(&_flash.position);
  const XMVECTOR forward = XMLoadFloat3(&_flash.direction);
  const XMVECTOR color =
    _flash.weapon == WeaponKind::PulseRifle ? XMVectorLerp(SideLight(_flash.hostile), CORE_LIGHT.v, 0.4f) : SLUG_LIGHT.v;
  const XMVECTOR light = Lit(color, FLASH_BRIGHTNESS * left, FLASH_COVER * left);

  AppendFacingSheet(_out, position, _eye, Lit(color, FLASH_GLOW_BRIGHTNESS * left, GLOW_COVER * left), FLASH_GLOW_METERS * size, 0.0f,
                    EffectTexture::Glow);
  // Seen down the barrel it is the front; seen from the side it is two sheets crossed along the barrel,
  // with the muzzle at the middle of the texture's left edge.
  AppendFlatSheet(_out, position, forward, light, FLASH_FRONT_METERS * size, _flash.turnRadians, EffectTexture::FlashFront);
  float sine = 0.0f;
  float cosine = 1.0f;
  XMScalarSinCos(&sine, &cosine, _flash.turnRadians);
  const XMVECTOR side = XMVector3Normalize(XMVector3Orthogonal(forward));
  const XMVECTOR up = XMVector3Cross(forward, side);
  const XMVECTOR halfLength = XMVectorScale(forward, FLASH_SIDE_LENGTH_METERS * size * 0.5f);
  const XMVECTOR middle = XMVectorAdd(position, halfLength);
  const float halfWidthMeters = FLASH_SIDE_HALF_WIDTH_METERS * size;
  AppendSheet(_out, middle, halfLength, XMVectorScale(XMVectorAdd(XMVectorScale(side, cosine), XMVectorScale(up, sine)), halfWidthMeters),
              light, EffectTexture::FlashSide);
  AppendSheet(_out, middle, halfLength,
              XMVectorScale(XMVectorSubtract(XMVectorScale(up, cosine), XMVectorScale(side, sine)), halfWidthMeters), light,
              EffectTexture::FlashSide);
}

void XM_CALLCONV AppendTexturedImpact(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Impact& _impact, FXMVECTOR _eye)
{
  const float spent = std::clamp(_impact.ageSeconds / SecondsOf(_impact.kind), 0.0f, 1.0f);
  const float left = 1.0f - spent;
  const XMVECTOR back = XMVectorNegate(XMLoadFloat3(&_impact.direction));
  const XMVECTOR position = XMVectorAdd(XMLoadFloat3(&_impact.position), XMVectorScale(back, SHEET_LIFT_METERS));
  // The glow is the first instant of a hit and is gone well before the rest.
  const float glowLeft = left * left;
  switch (_impact.kind)
  {
  case ImpactKind::Shield:
  {
    // The shield takes the shot on its surface: its cells light up in a ring that spreads from the point.
    const float radiusMeters = SHIELD_IMPACT_RADIUS_METERS * (0.25f + 0.75f * spent);
    AppendFlatSheet(_out, position, back, Lit(SHIELD_LIGHT.v, IMPACT_BRIGHTNESS * left, IMPACT_COVER * left), radiusMeters,
                    _impact.turnRadians, EffectTexture::ShieldRipple);
    AppendFacingSheet(_out, position, _eye, Lit(SHIELD_LIGHT.v, IMPACT_GLOW_BRIGHTNESS * glowLeft, GLOW_COVER * glowLeft),
                      IMPACT_GLOW_METERS, 0.0f, EffectTexture::Glow);
    break;
  }
  case ImpactKind::Plating:
    AppendCrossedSheets(_out, position, back, Lit(PLATING_LIGHT.v, IMPACT_BRIGHTNESS * left, IMPACT_COVER * left),
                        PLATING_SPARK_METERS * (0.35f + 0.65f * spent), _impact.turnRadians, EffectTexture::Sparks);
    AppendFacingSheet(_out, position, _eye, Lit(PLATING_LIGHT.v, IMPACT_GLOW_BRIGHTNESS * glowLeft, GLOW_COVER * glowLeft),
                      IMPACT_GLOW_METERS, 0.0f, EffectTexture::Glow);
    break;
  case ImpactKind::ShieldBreak:
  {
    const float radiusMeters = SHIELD_BREAK_RADIUS_METERS * (0.2f + 0.8f * spent);
    const XMVECTOR color = XMVectorLerp(SHIELD_LIGHT.v, CORE_LIGHT.v, 0.4f);
    const XMVECTOR light = Lit(color, IMPACT_BRIGHTNESS * left, IMPACT_COVER * left);
    AppendFlatSheet(_out, position, back, light, radiusMeters, _impact.turnRadians, EffectTexture::ShieldRipple);
    AppendCrossedSheets(_out, position, back, light, radiusMeters, _impact.turnRadians, EffectTexture::Sparks);
    AppendFacingSheet(_out, position, _eye, Lit(color, IMPACT_GLOW_BRIGHTNESS * glowLeft, GLOW_COVER * glowLeft), IMPACT_GLOW_METERS * 2.0f,
                      0.0f, EffectTexture::Glow);
    break;
  }
  case ImpactKind::Surface:
    AppendCrossedSheets(_out, position, back, Lit(SideLight(_impact.hostile), IMPACT_BRIGHTNESS * left, IMPACT_COVER * left),
                        SURFACE_SPARK_METERS * (0.35f + 0.65f * spent), _impact.turnRadians, EffectTexture::Sparks);
    break;
  }
}

void AppendDashStreak(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::DashStreak& _streak)
{
  const XMVECTOR from = XMLoadFloat3(&_streak.from);
  const XMVECTOR to = XMLoadFloat3(&_streak.to);
  if (_streak.flare)
  {
    const float spent = std::clamp(_streak.ageSeconds / DASH_FLARE_SECONDS, 0.0f, 1.0f);
    const float radiusMeters = DASH_FLARE_RADIUS_METERS * (0.3f + 0.7f * spent);
    AppendRing(_out, from, XMVectorSubtract(to, from), XMVectorZero(),
               Lit(SideLight(_streak.hostile), IMPACT_BRIGHTNESS * (1.0f - spent), IMPACT_COVER * (1.0f - spent)), radiusMeters * 0.7f,
               radiusMeters);
    return;
  }
  const float left = 1.0f - std::clamp(_streak.ageSeconds / DASH_STREAK_SECONDS, 0.0f, 1.0f);
  const XMVECTOR light = Lit(SideLight(_streak.hostile), DASH_BRIGHTNESS * left, DASH_COVER * left);
  AppendBeam(_out, from, to, light, light, DASH_STREAK_HALF_WIDTH_METERS * (0.4f + 0.6f * left));
}

} // namespace

XMVECTOR XM_CALLCONV CombatEffects::BoltHead(const Bolt& _bolt) noexcept
{
  return PointAlong(_bolt, _bolt.drawnMeters);
}

void CombatEffects::Play(std::span<const CombatEvent> _events, const Scene& _scene)
{
  for (Tracer& tracer : m_tracers)
  {
    tracer.fresh = false;
  }

  for (const CombatEvent& event : _events)
  {
    switch (event.kind)
    {
    case CombatEventKind::Fired:
      PlayFired(event, _scene);
      break;
    case CombatEventKind::Hit:
      PlayHit(event, _scene);
      break;
    case CombatEventKind::ShieldBroke:
      // The hit that broke it came just before, and landed on a shield that was still up.
      if (Seen* const target = FindSeen(event.target); target != nullptr)
      {
        target->shieldDown = true;
      }
      AddImpact({.position = event.position, .direction = event.direction, .kind = ImpactKind::ShieldBreak});
      break;
    case CombatEventKind::Killed:
      break; // the body says it (ADR-020)
    }
  }

  // A slug nobody stopped ended on the ground or on cover, and marks where.
  for (const Tracer& tracer : m_tracers)
  {
    if (tracer.fresh && tracer.endsOnSurface)
    {
      XMFLOAT3 direction{};
      XMStoreFloat3(&direction, XMVector3Normalize(XMVectorSubtract(XMLoadFloat3(&tracer.to), XMLoadFloat3(&tracer.shotFrom))));
      AddImpact({.position = tracer.to, .direction = direction, .kind = ImpactKind::Surface, .hostile = tracer.hostile});
    }
  }
}

void CombatEffects::PlayFired(const CombatEvent& _event, const Scene& _scene)
{
  if (_event.weapon == WeaponKind::Strike)
  {
    return; // a blow is the body's to show. It has no muzzle, and nothing flies
  }
  const XMVECTOR origin = XMLoadFloat3(&_event.position);
  const XMVECTOR aim = XMLoadFloat3(&_event.direction);
  if (XMVectorGetX(XMVector3Length(aim)) < SHORTEST_METERS)
  {
    return;
  }
  const XMVECTOR direction = XMVector3Normalize(aim);

  // The lights leave from the muzzle as it is drawn. The shot itself leaves from the chest (SoldierShape.h).
  XMVECTOR muzzle = origin;
  if (_scene.cast != nullptr)
  {
    if (const SoldierCast::Member* const shooter = _scene.cast->Find(_event.source); shooter != nullptr)
    {
      const XMVECTOR drawn = XMVector3Transform(shooter->animator.MuzzleInModel(), XMLoadFloat4x4(&shooter->modelToWorld));
      if (XMVectorGetX(XMVector3Length(XMVectorSubtract(drawn, origin))) < MUZZLE_REACH_METERS)
      {
        muzzle = drawn;
      }
    }
  }

  const bool hostile = _event.source != _scene.own;
  const bool ahead = !hostile && _scene.ownAhead;
  Flash flash{.weapon = _event.weapon, .hostile = hostile};
  XMStoreFloat3(&flash.position, muzzle);
  XMStoreFloat3(&flash.direction, direction);
  flash.turnRadians = std::fmod(static_cast<float>(m_flashCount % 1024U) * IMPACT_TURN_RADIANS, XM_2PI);
  ++m_flashCount;
  Keep(m_flashes, MAX_FLASHES, flash);

  const WeaponSpec& spec = SpecOf(_event.weapon);
  const std::optional<float> surfaceMeters = m_arena->RayMeters(origin, direction, spec.reachMeters);
  const float endMeters = surfaceMeters.value_or(spec.reachMeters);
  if (spec.boltMetersPerSecond > 0.0f)
  {
    Bolt bolt{.endMeters = endMeters,
              .leadSecondsLeft = hostile ? std::clamp(_scene.leadSeconds, 0.0f, MAX_LEAD_SECONDS) : 0.0f,
              .source = _event.source,
              .hostile = hostile,
              .endsOnSurface = surfaceMeters.has_value()};
    if (ahead)
    {
      // By the clock the events arrive on the bolt has not left yet.
      bolt.aheadSecondsLeft = std::clamp(_scene.leadSeconds, 0.0f, MAX_LEAD_SECONDS);
      bolt.wireMeters = -bolt.aheadSecondsLeft * spec.boltMetersPerSecond;
    }
    bolt.meetsSoldiers = bolt.leadSecondsLeft > 0.0f || bolt.aheadSecondsLeft > 0.0f;
    bolt.serial = ++m_boltsMade;
    XMStoreFloat3(&bolt.origin, origin);
    XMStoreFloat3(&bolt.direction, direction);
    XMStoreFloat3(&bolt.muzzleOffset, XMVectorSubtract(muzzle, origin));
    Keep(m_bolts, MAX_BOLTS, bolt);
    return;
  }

  // The hit of a shot fired ahead comes too late to shorten its tracer, so it ends on whoever is in its way.
  const std::optional<float> metMeters =
    ahead ? MeetsMeters(origin, direction, endMeters, _event.source, _scene.others) : std::optional<float>{};
  Tracer tracer{.source = _event.source, .hostile = hostile, .endsOnSurface = surfaceMeters.has_value() && !metMeters.has_value()};
  XMStoreFloat3(&tracer.from, muzzle);
  XMStoreFloat3(&tracer.shotFrom, origin);
  XMStoreFloat3(&tracer.to, XMVectorAdd(origin, XMVectorScale(direction, metMeters.value_or(endMeters))));
  Keep(m_tracers, MAX_TRACERS, tracer);
}

void CombatEffects::PlayHit(const CombatEvent& _event, const Scene& _scene)
{
  // Someone never drawn has no shield to be seen up, and the hit is drawn on plating.
  const Seen* const target = FindSeen(_event.target);
  const bool onShield = target != nullptr && !target->shieldDown;
  AddImpact({.position = _event.position,
             .direction = _event.direction,
             .kind = onShield ? ImpactKind::Shield : ImpactKind::Plating,
             .hostile = _event.source != _scene.own});

  if (SpecOf(_event.weapon).boltMetersPerSecond > 0.0f)
  {
    EndBoltAt(_event);
    return;
  }
  // The slug stopped here, and so does the tracer of the shot, which these same events fired.
  const auto tracer = std::ranges::find_if(m_tracers.rbegin(), m_tracers.rend(),
                                           [&_event](const Tracer& _tracer) { return _tracer.fresh && _tracer.source == _event.source; });
  if (tracer != m_tracers.rend())
  {
    tracer->to = _event.position;
    tracer->endsOnSurface = false;
  }
}

void CombatEffects::EndBoltAt(const CombatEvent& _event) noexcept
{
  // The server does not say which bolt hit. It is the one of this shooter that, by the clock the events
  // arrive on, has flown about as far as the hit is from where it started.
  const XMVECTOR hit = XMLoadFloat3(&_event.position);
  auto nearest = m_bolts.end();
  float nearestMeters = BOLT_MATCH_METERS;
  for (auto bolt = m_bolts.begin(); bolt != m_bolts.end(); ++bolt)
  {
    if (bolt->source != _event.source)
    {
      continue;
    }
    const float hitMeters = XMVectorGetX(XMVector3Dot(XMVectorSubtract(hit, XMLoadFloat3(&bolt->origin)), XMLoadFloat3(&bolt->direction)));
    const float apartMeters = std::abs(bolt->wireMeters - hitMeters);
    if (apartMeters <= nearestMeters)
    {
      nearest = bolt;
      nearestMeters = apartMeters;
    }
  }
  if (nearest != m_bolts.end())
  {
    m_bolts.erase(nearest);
  }
}

void CombatEffects::AddImpact(const Impact& _impact)
{
  Impact impact = _impact;
  impact.turnRadians = std::fmod(static_cast<float>(m_impactCount % 1024U) * IMPACT_TURN_RADIANS, XM_2PI);
  ++m_impactCount;
  Keep(m_impacts, MAX_IMPACTS, impact);
}

void CombatEffects::Advance(float _deltaSeconds, std::span<const SoldierView> _soldiers, SoldierId _own)
{
  const float deltaSeconds = std::max(_deltaSeconds, 0.0f);
  FollowSoldiers(_soldiers, _own);
  AdvanceBolts(deltaSeconds, _soldiers);
  Age(m_tracers, deltaSeconds, TRACER_SECONDS);
  Age(m_flashes, deltaSeconds, FLASH_SECONDS);
  for (Impact& impact : m_impacts)
  {
    impact.ageSeconds += deltaSeconds;
  }
  std::erase_if(m_impacts, [](const Impact& _impact) { return !(_impact.ageSeconds < SecondsOf(_impact.kind)); });
  for (DashStreak& streak : m_dashStreaks)
  {
    streak.ageSeconds += deltaSeconds;
  }
  std::erase_if(m_dashStreaks, [](const DashStreak& _streak)
                { return !(_streak.ageSeconds < (_streak.flare ? DASH_FLARE_SECONDS : DASH_STREAK_SECONDS)); });
}

void CombatEffects::AdvanceBolts(float _deltaSeconds, std::span<const SoldierView> _soldiers)
{
  const float metersPerSecond = PULSE_RIFLE.boltMetersPerSecond;
  for (Bolt& bolt : m_bolts)
  {
    bolt.wireMeters += metersPerSecond * _deltaSeconds;
    if (bolt.spent)
    {
      continue;
    }
    const float madeUpSeconds = std::min(bolt.leadSecondsLeft, _deltaSeconds * BOLT_CATCH_UP_SCALE);
    bolt.leadSecondsLeft -= madeUpSeconds;
    const float heldBackSeconds = std::min(bolt.aheadSecondsLeft, _deltaSeconds * BOLT_HOLD_BACK_SCALE);
    bolt.aheadSecondsLeft -= heldBackSeconds;
    float stepMeters = std::min(metersPerSecond * (_deltaSeconds + madeUpSeconds - heldBackSeconds), bolt.endMeters - bolt.drawnMeters);

    bool stopped = false;
    // The player's own bolt is back on the server's clock once it has given up its head start, and waits for the word again.
    if (bolt.meetsSoldiers && (bolt.hostile || heldBackSeconds > 0.0f))
    {
      // A bolt drawn ahead of the server's word on it cannot wait for that word: it ends on whoever is
      // in its way as drawn, as the server's bolt ends on whoever is in its way (Simulation::StepBolts).
      const XMVECTOR direction = XMLoadFloat3(&bolt.direction);
      const XMVECTOR from = XMVectorAdd(XMLoadFloat3(&bolt.origin), XMVectorScale(direction, bolt.drawnMeters));
      if (const std::optional<float> meters = MeetsMeters(from, direction, stepMeters, bolt.source, _soldiers); meters.has_value())
      {
        stepMeters = *meters;
        stopped = true;
      }
    }

    bolt.drawnMeters += stepMeters;
    if (stopped)
    {
      bolt.spent = true;
    }
    else if (!(bolt.drawnMeters < bolt.endMeters))
    {
      bolt.spent = true;
      if (bolt.endsOnSurface)
      {
        Impact impact{.direction = bolt.direction, .kind = ImpactKind::Surface, .hostile = bolt.hostile};
        XMStoreFloat3(&impact.position, PointAlong(bolt, bolt.endMeters));
        AddImpact(impact);
      }
    }
  }
  // A spent bolt is kept until a hit that names it could no longer arrive.
  std::erase_if(m_bolts, [](const Bolt& _bolt) { return _bolt.spent && _bolt.wireMeters >= _bolt.drawnMeters + BOLT_MATCH_METERS; });
}

void CombatEffects::FollowSoldiers(std::span<const SoldierView> _soldiers, SoldierId _own)
{
  for (Seen& seen : m_seen)
  {
    seen.seen = false;
  }
  for (const SoldierView& soldier : _soldiers)
  {
    Seen* seen = FindSeen(soldier.id);
    if (seen == nullptr)
    {
      seen = &m_seen.emplace_back(Seen{.id = soldier.id, .feet = soldier.feet, .shieldPoints = soldier.shieldPoints});
    }
    else if (seen->seen)
    {
      continue; // shown twice in one frame: the first one stands
    }
    seen->seen = true;

    // A shield that shows empty is down, and stays down for the hits that follow until it is seen to refill.
    // A soldier is shown a little in the past, so a shield the server just broke may still show points.
    if (!(soldier.shieldPoints > 0.0f))
    {
      seen->shieldDown = true;
    }
    else if (soldier.shieldPoints > seen->shieldPoints + SHIELD_REFILL_POINTS)
    {
      seen->shieldDown = false;
    }
    seen->shieldPoints = soldier.shieldPoints;

    const bool dashing = soldier.dashing && soldier.platingPoints > 0.0f;
    if (dashing)
    {
      const XMVECTOR lift = XMVectorSet(0.0f, DASH_STREAK_HEIGHT_METERS, 0.0f, 0.0f);
      const XMVECTOR from = XMVectorAdd(XMLoadFloat3(&seen->feet), lift);
      const XMVECTOR to = XMVectorAdd(XMLoadFloat3(&soldier.feet), lift);
      const float movedMeters = XMVectorGetX(XMVector3Length(XMVectorSubtract(to, from)));
      if (movedMeters > SHORTEST_METERS && movedMeters < DASH_TELEPORT_METERS)
      {
        DashStreak streak{.hostile = soldier.id != _own};
        XMStoreFloat3(&streak.from, from);
        XMStoreFloat3(&streak.to, to);
        if (!seen->flared)
        {
          // The first ground a dash covers says which way it goes: the flare faces along it.
          seen->flared = true;
          DashStreak flare = streak;
          flare.flare = true;
          Keep(m_dashStreaks, MAX_DASH_STREAKS, flare);
        }
        Keep(m_dashStreaks, MAX_DASH_STREAKS, streak);
      }
    }
    else
    {
      seen->flared = false;
    }
    seen->feet = soldier.feet;
  }
  std::erase_if(m_seen, [](const Seen& _seen) { return !_seen.seen; });
}

CombatEffects::Seen* CombatEffects::FindSeen(SoldierId _id) noexcept
{
  const auto found = std::ranges::find(m_seen, _id, &Seen::id);
  return found == m_seen.end() ? nullptr : &*found;
}

void CombatEffects::Build(std::vector<Neuron::EffectVertex>& _outVertices) const
{
  AppendLights(_outVertices, nullptr);
}

void XM_CALLCONV CombatEffects::Build(std::vector<Neuron::EffectVertex>& _outVertices, FXMVECTOR _eyeMeters) const
{
  XMFLOAT3 eyeMeters{};
  XMStoreFloat3(&eyeMeters, _eyeMeters);
  AppendLights(_outVertices, &eyeMeters);
}

std::size_t XM_CALLCONV CombatEffects::Lights(std::span<Neuron::PointLight> _outLights, FXMVECTOR _eyeMeters) const
{
  struct Candidate
  {
    float metersFromEye = 0.0f;
    Neuron::PointLight light;
  };
  std::vector<Candidate> candidates;
  candidates.reserve(m_bolts.size() + m_impacts.size() + m_flashes.size());
  const auto add = [&](const XMFLOAT3& _place, const XMVECTORF32& _color, float _strength, float _reachMeters)
  {
    const float metersFromEye = XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&_place), _eyeMeters)));
    if (metersFromEye > FIGHT_LIGHT_SEEN_METERS || !(_strength > 0.0f))
    {
      return;
    }
    Neuron::PointLight light{.placeMeters = _place, .reachMeters = _reachMeters};
    XMStoreFloat3(&light.color, XMVectorScale(_color.v, _strength));
    candidates.push_back({.metersFromEye = metersFromEye, .light = light});
  };
  for (const Bolt& bolt : m_bolts)
  {
    if (!bolt.spent && bolt.drawnMeters > 0.0f)
    {
      XMFLOAT3 head{};
      XMStoreFloat3(&head, BoltHead(bolt));
      add(head, bolt.hostile ? HOSTILE_LIGHT : OWN_LIGHT, BOLT_LIGHT_STRENGTH, BOLT_LIGHT_REACH_METERS);
    }
  }
  for (const Flash& flash : m_flashes)
  {
    const float left = 1.0f - std::clamp(flash.ageSeconds / FLASH_SECONDS, 0.0f, 1.0f);
    const XMVECTORF32& color = flash.weapon == WeaponKind::PulseRifle ? (flash.hostile ? HOSTILE_LIGHT : OWN_LIGHT) : SLUG_LIGHT;
    add(flash.position, color, FLASH_LIGHT_STRENGTH * left, FLASH_LIGHT_REACH_METERS);
  }
  for (const Impact& impact : m_impacts)
  {
    const float left = 1.0f - std::clamp(impact.ageSeconds / SecondsOf(impact.kind), 0.0f, 1.0f);
    const bool breaks = impact.kind == ImpactKind::ShieldBreak;
    const bool onShield = breaks || impact.kind == ImpactKind::Shield;
    // A little off what was hit, on the side the shot came from, or the light would lie within the surface.
    XMFLOAT3 place{};
    XMStoreFloat3(&place, XMVectorSubtract(XMLoadFloat3(&impact.position), XMVectorScale(XMLoadFloat3(&impact.direction), 0.3f)));
    const XMVECTORF32& color = onShield                             ? SHIELD_LIGHT
                               : impact.kind == ImpactKind::Plating ? PLATING_LIGHT
                               : impact.hostile                     ? HOSTILE_LIGHT
                                                                    : OWN_LIGHT;
    add(place, color, (breaks ? SHIELD_BREAK_LIGHT_STRENGTH : IMPACT_LIGHT_STRENGTH) * left,
        breaks ? SHIELD_BREAK_LIGHT_REACH_METERS : IMPACT_LIGHT_REACH_METERS);
  }
  const std::size_t count = std::min(candidates.size(), _outLights.size());
  std::ranges::partial_sort(candidates, candidates.begin() + static_cast<std::ptrdiff_t>(count), {}, &Candidate::metersFromEye);
  std::ranges::transform(candidates | std::views::take(count), _outLights.begin(), &Candidate::light);
  return count;
}

void CombatEffects::AppendLights(std::vector<Neuron::EffectVertex>& _outVertices, const XMFLOAT3* _eyeMeters) const
{
  const bool textured = _eyeMeters != nullptr;
  const XMVECTOR eye = textured ? XMLoadFloat3(_eyeMeters) : XMVectorZero();
  _outVertices.clear();
  for (const Bolt& bolt : m_bolts)
  {
    if (bolt.spent || !(bolt.drawnMeters > 0.0f))
    {
      continue;
    }
    if (textured)
    {
      AppendTexturedBolt(_outVertices, bolt, eye);
    }
    else
    {
      AppendBolt(_outVertices, bolt);
    }
  }
  for (const Impact& impact : m_impacts)
  {
    if (textured)
    {
      AppendTexturedImpact(_outVertices, impact, eye);
    }
    else
    {
      AppendImpact(_outVertices, impact);
    }
  }
  for (const Flash& flash : m_flashes)
  {
    if (textured)
    {
      AppendTexturedFlash(_outVertices, flash, eye);
    }
    else
    {
      AppendFlash(_outVertices, flash);
    }
  }
  for (const Tracer& tracer : m_tracers)
  {
    const float left = 1.0f - std::clamp(tracer.ageSeconds / TRACER_SECONDS, 0.0f, 1.0f);
    const XMVECTOR color = XMVectorLerp(SLUG_LIGHT.v, SideLight(tracer.hostile), 0.35f);
    // Fainter at the muzzle than where it lands, so that it reads as going somewhere.
    AppendBeam(_outVertices, XMLoadFloat3(&tracer.from), XMLoadFloat3(&tracer.to),
               Lit(color, TRACER_BRIGHTNESS * left * 0.3f, TRACER_COVER * left * 0.3f),
               Lit(color, TRACER_BRIGHTNESS * left, TRACER_COVER * left), TRACER_HALF_WIDTH_METERS);
  }
  for (const DashStreak& streak : m_dashStreaks)
  {
    AppendDashStreak(_outVertices, streak);
    if (textured && streak.flare)
    {
      // The ring at the start of a dash gets a bloom behind it.
      const float left = 1.0f - std::clamp(streak.ageSeconds / DASH_FLARE_SECONDS, 0.0f, 1.0f);
      AppendFacingSheet(_outVertices, XMLoadFloat3(&streak.from), eye,
                        Lit(SideLight(streak.hostile), DASH_GLOW_BRIGHTNESS * left, GLOW_COVER * left), DASH_GLOW_METERS, 0.0f,
                        EffectTexture::Glow);
    }
  }
}

} // namespace Game
