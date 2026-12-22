#include "pch.h"

#include "CombatEffects.h"

#include "EffectShape.h"
#include "SoldierShape.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace Game
{

namespace
{

// The colors of the fight's lights, in linear light. The player's own are cold and everyone else's are
// hot, so a bolt says at a glance whether it is one to get out of the way of. A shield answers in its
// own color whoever's it is, and plating throws sparks of hot metal.
constexpr DirectX::XMVECTORF32 OWN_LIGHT = {{{0.20f, 0.75f, 1.0f, 1.0f}}};
constexpr DirectX::XMVECTORF32 HOSTILE_LIGHT = {{{1.0f, 0.22f, 0.08f, 1.0f}}};
constexpr DirectX::XMVECTORF32 CORE_LIGHT = {{{1.0f, 0.95f, 0.9f, 1.0f}}};
constexpr DirectX::XMVECTORF32 SLUG_LIGHT = {{{1.0f, 0.8f, 0.45f, 1.0f}}};
constexpr DirectX::XMVECTORF32 SHIELD_LIGHT = {{{0.35f, 0.6f, 1.0f, 1.0f}}};
constexpr DirectX::XMVECTORF32 PLATING_LIGHT = {{{1.0f, 0.55f, 0.15f, 1.0f}}};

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
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Lit(DirectX::FXMVECTOR _color, float _brightness, float _cover) noexcept
{
  return DirectX::XMVectorSetW(DirectX::XMVectorScale(_color, _brightness), _cover);
}

[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV SideLight(bool _hostile) noexcept
{
  return _hostile ? HOSTILE_LIGHT.v : OWN_LIGHT.v;
}

// A point on a bolt's flight. The first stretch leans toward the muzzle the bolt was drawn leaving.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV PointAlong(const CombatEffects::Bolt& _bolt, float _meters) noexcept
{
  const DirectX::XMVECTOR onLine =
    DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&_bolt.origin), DirectX::XMVectorScale(DirectX::XMLoadFloat3(&_bolt.direction), _meters));
  const float lean = std::max(0.0f, 1.0f - _meters / BOLT_JOIN_METERS);
  return DirectX::XMVectorAdd(onLine, DirectX::XMVectorScale(DirectX::XMLoadFloat3(&_bolt.muzzleOffset), lean));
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
void XM_CALLCONV AppendSparks(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _position, DirectX::FXMVECTOR _away,
                              DirectX::FXMVECTOR _light, std::uint32_t _count, float _lengthMeters, float _spreadRadians,
                              float _turnRadians, float _spent)
{
  const DirectX::XMVECTOR side = DirectX::XMVector3Normalize(DirectX::XMVector3Orthogonal(_away));
  const DirectX::XMVECTOR up = DirectX::XMVector3Cross(_away, side);
  const DirectX::XMVECTOR dark = DirectX::XMVectorZero();
  for (std::uint32_t spark = 0; spark < _count; ++spark)
  {
    float aroundSine = 0.0f;
    float aroundCosine = 1.0f;
    DirectX::XMScalarSinCos(&aroundSine, &aroundCosine,
                            _turnRadians + DirectX::XM_2PI * static_cast<float>(spark) / static_cast<float>(_count));
    // Every other spark leans half as far, so that they do not all lie on one cone.
    float leanSine = 0.0f;
    float leanCosine = 1.0f;
    DirectX::XMScalarSinCos(&leanSine, &leanCosine, spark % 2 == 0 ? _spreadRadians : _spreadRadians * 0.5f);
    const DirectX::XMVECTOR around =
      DirectX::XMVectorAdd(DirectX::XMVectorScale(side, aroundCosine), DirectX::XMVectorScale(up, aroundSine));
    const DirectX::XMVECTOR flight =
      DirectX::XMVectorAdd(DirectX::XMVectorScale(_away, leanCosine), DirectX::XMVectorScale(around, leanSine));
    const DirectX::XMVECTOR tail = DirectX::XMVectorAdd(_position, DirectX::XMVectorScale(flight, _lengthMeters * _spent * 0.6f));
    const DirectX::XMVECTOR head =
      DirectX::XMVectorAdd(_position, DirectX::XMVectorScale(flight, _lengthMeters * (0.15f + 0.85f * _spent)));
    AppendSpindle(_out, tail, head, dark, _light, SPARK_RADIUS_METERS, 0.7f);
  }
}

void AppendBolt(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Bolt& _bolt)
{
  const DirectX::XMVECTOR head = PointAlong(_bolt, _bolt.drawnMeters);
  const DirectX::XMVECTOR tail = PointAlong(_bolt, std::max(0.0f, _bolt.drawnMeters - BOLT_LENGTH_METERS));
  // The tail fades to nothing, and the head carries a core hot enough to read against a bright sky.
  AppendSpindle(_out, tail, head, DirectX::XMVectorZero(), Lit(SideLight(_bolt.hostile), BOLT_BRIGHTNESS, BOLT_COVER), BOLT_RADIUS_METERS,
                BOLT_WAIST);
  const DirectX::XMVECTOR coreTail = PointAlong(_bolt, std::max(0.0f, _bolt.drawnMeters - BOLT_CORE_LENGTH_METERS));
  const DirectX::XMVECTOR coreLight = DirectX::XMVectorLerp(SideLight(_bolt.hostile), CORE_LIGHT.v, 0.25f);
  AppendSpindle(_out, coreTail, head, DirectX::XMVectorZero(), Lit(coreLight, BOLT_CORE_BRIGHTNESS, 1.0f), BOLT_CORE_RADIUS_METERS,
                BOLT_CORE_WAIST);
}

void AppendFlash(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Flash& _flash)
{
  const float left = 1.0f - _flash.ageSeconds / FLASH_SECONDS;
  const float size = 0.5f + 0.5f * left;
  const DirectX::XMVECTOR position = DirectX::XMLoadFloat3(&_flash.position);
  const DirectX::XMVECTOR forward = DirectX::XMLoadFloat3(&_flash.direction);
  const DirectX::XMVECTOR side = DirectX::XMVector3Normalize(DirectX::XMVector3Orthogonal(forward));
  const DirectX::XMVECTOR up = DirectX::XMVector3Cross(forward, side);
  const DirectX::XMVECTOR color =
    _flash.weapon == WeaponKind::PulseRifle ? DirectX::XMVectorLerp(SideLight(_flash.hostile), CORE_LIGHT.v, 0.4f) : SLUG_LIGHT.v;
  const DirectX::XMVECTOR light = Lit(color, FLASH_BRIGHTNESS * left, FLASH_COVER * left);
  const DirectX::XMVECTOR dark = DirectX::XMVectorZero();

  // A tongue out of the barrel and four short ones square to it.
  AppendSpindle(_out, position, DirectX::XMVectorAdd(position, DirectX::XMVectorScale(forward, FLASH_LENGTH_METERS * size)), light, dark,
                FLASH_RADIUS_METERS * size, 0.25f);
  const float sideMeters = FLASH_SIDE_METERS * size;
  AppendSpindle(_out, position, DirectX::XMVectorAdd(position, DirectX::XMVectorScale(side, sideMeters)), light, dark,
                FLASH_RADIUS_METERS * size * 0.5f, 0.2f);
  AppendSpindle(_out, position, DirectX::XMVectorSubtract(position, DirectX::XMVectorScale(side, sideMeters)), light, dark,
                FLASH_RADIUS_METERS * size * 0.5f, 0.2f);
  AppendSpindle(_out, position, DirectX::XMVectorAdd(position, DirectX::XMVectorScale(up, sideMeters)), light, dark,
                FLASH_RADIUS_METERS * size * 0.5f, 0.2f);
  AppendSpindle(_out, position, DirectX::XMVectorSubtract(position, DirectX::XMVectorScale(up, sideMeters)), light, dark,
                FLASH_RADIUS_METERS * size * 0.5f, 0.2f);
}

void AppendImpact(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::Impact& _impact)
{
  const float spent = std::clamp(_impact.ageSeconds / SecondsOf(_impact.kind), 0.0f, 1.0f);
  const float left = 1.0f - spent;
  const DirectX::XMVECTOR position = DirectX::XMLoadFloat3(&_impact.position);
  const DirectX::XMVECTOR shot = DirectX::XMLoadFloat3(&_impact.direction);
  const DirectX::XMVECTOR back = DirectX::XMVectorNegate(shot);
  const DirectX::XMVECTOR dark = DirectX::XMVectorZero();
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
    const DirectX::XMVECTOR light =
      Lit(DirectX::XMVectorLerp(SHIELD_LIGHT.v, CORE_LIGHT.v, 0.4f), IMPACT_BRIGHTNESS * left, IMPACT_COVER * left);
    AppendRing(_out, position, back, dark, light, radiusMeters * 0.8f, radiusMeters);
    AppendSparks(_out, position, back, light, SHIELD_BREAK_SHARDS, SHIELD_BREAK_RADIUS_METERS, DirectX::XM_PIDIV2, _impact.turnRadians,
                 spent);
    break;
  }
  case ImpactKind::Surface:
    AppendSparks(_out, position, back, Lit(SideLight(_impact.hostile), IMPACT_BRIGHTNESS * left, IMPACT_COVER * left), SURFACE_SPARKS,
                 SURFACE_SPARK_METERS, 1.2f, _impact.turnRadians, spent);
    break;
  }
}

void AppendDashStreak(std::vector<Neuron::EffectVertex>& _out, const CombatEffects::DashStreak& _streak)
{
  const DirectX::XMVECTOR from = DirectX::XMLoadFloat3(&_streak.from);
  const DirectX::XMVECTOR to = DirectX::XMLoadFloat3(&_streak.to);
  if (_streak.flare)
  {
    const float spent = std::clamp(_streak.ageSeconds / DASH_FLARE_SECONDS, 0.0f, 1.0f);
    const float radiusMeters = DASH_FLARE_RADIUS_METERS * (0.3f + 0.7f * spent);
    AppendRing(_out, from, DirectX::XMVectorSubtract(to, from), DirectX::XMVectorZero(),
               Lit(SideLight(_streak.hostile), IMPACT_BRIGHTNESS * (1.0f - spent), IMPACT_COVER * (1.0f - spent)), radiusMeters * 0.7f,
               radiusMeters);
    return;
  }
  const float left = 1.0f - std::clamp(_streak.ageSeconds / DASH_STREAK_SECONDS, 0.0f, 1.0f);
  const DirectX::XMVECTOR light = Lit(SideLight(_streak.hostile), DASH_BRIGHTNESS * left, DASH_COVER * left);
  AppendBeam(_out, from, to, light, light, DASH_STREAK_HALF_WIDTH_METERS * (0.4f + 0.6f * left));
}

} // namespace

DirectX::XMVECTOR XM_CALLCONV CombatEffects::BoltHead(const Bolt& _bolt) noexcept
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
      DirectX::XMFLOAT3 direction{};
      DirectX::XMStoreFloat3(&direction, DirectX::XMVector3Normalize(DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&tracer.to),
                                                                                               DirectX::XMLoadFloat3(&tracer.shotFrom))));
      AddImpact({.position = tracer.to, .direction = direction, .kind = ImpactKind::Surface, .hostile = tracer.hostile});
    }
  }
}

void CombatEffects::PlayFired(const CombatEvent& _event, const Scene& _scene)
{
  const DirectX::XMVECTOR origin = DirectX::XMLoadFloat3(&_event.position);
  const DirectX::XMVECTOR aim = DirectX::XMLoadFloat3(&_event.direction);
  if (DirectX::XMVectorGetX(DirectX::XMVector3Length(aim)) < SHORTEST_METERS)
  {
    return;
  }
  const DirectX::XMVECTOR direction = DirectX::XMVector3Normalize(aim);

  // The lights leave from the muzzle as it is drawn. The shot itself leaves from the chest (SoldierShape.h).
  DirectX::XMVECTOR muzzle = origin;
  if (_scene.cast != nullptr)
  {
    if (const SoldierCast::Member* const shooter = _scene.cast->Find(_event.source); shooter != nullptr)
    {
      const DirectX::XMVECTOR drawn =
        DirectX::XMVector3Transform(shooter->animator.MuzzleInModel(), DirectX::XMLoadFloat4x4(&shooter->modelToWorld));
      if (DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(drawn, origin))) < MUZZLE_REACH_METERS)
      {
        muzzle = drawn;
      }
    }
  }

  const bool hostile = _event.source != _scene.own;
  Flash flash{.weapon = _event.weapon, .hostile = hostile};
  DirectX::XMStoreFloat3(&flash.position, muzzle);
  DirectX::XMStoreFloat3(&flash.direction, direction);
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
    bolt.meetsSoldiers = bolt.leadSecondsLeft > 0.0f;
    DirectX::XMStoreFloat3(&bolt.origin, origin);
    DirectX::XMStoreFloat3(&bolt.direction, direction);
    DirectX::XMStoreFloat3(&bolt.muzzleOffset, DirectX::XMVectorSubtract(muzzle, origin));
    Keep(m_bolts, MAX_BOLTS, bolt);
    return;
  }

  Tracer tracer{.source = _event.source, .hostile = hostile, .endsOnSurface = surfaceMeters.has_value()};
  DirectX::XMStoreFloat3(&tracer.from, muzzle);
  DirectX::XMStoreFloat3(&tracer.shotFrom, origin);
  DirectX::XMStoreFloat3(&tracer.to, DirectX::XMVectorAdd(origin, DirectX::XMVectorScale(direction, endMeters)));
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
  const DirectX::XMVECTOR hit = DirectX::XMLoadFloat3(&_event.position);
  auto nearest = m_bolts.end();
  float nearestMeters = BOLT_MATCH_METERS;
  for (auto bolt = m_bolts.begin(); bolt != m_bolts.end(); ++bolt)
  {
    if (bolt->source != _event.source)
    {
      continue;
    }
    const float hitMeters = DirectX::XMVectorGetX(
      DirectX::XMVector3Dot(DirectX::XMVectorSubtract(hit, DirectX::XMLoadFloat3(&bolt->origin)), DirectX::XMLoadFloat3(&bolt->direction)));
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
  impact.turnRadians = std::fmod(static_cast<float>(m_impactCount % 1024U) * IMPACT_TURN_RADIANS, DirectX::XM_2PI);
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
    float stepMeters = std::min(metersPerSecond * (_deltaSeconds + madeUpSeconds), bolt.endMeters - bolt.drawnMeters);

    bool stopped = false;
    if (bolt.meetsSoldiers)
    {
      // A bolt drawn ahead of the server's word on it cannot wait for that word: it ends on whoever is
      // in its way as drawn, as the server's bolt ends on whoever is in its way (Simulation::StepBolts).
      const DirectX::XMVECTOR direction = DirectX::XMLoadFloat3(&bolt.direction);
      const DirectX::XMVECTOR from =
        DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&bolt.origin), DirectX::XMVectorScale(direction, bolt.drawnMeters));
      for (const SoldierView& soldier : _soldiers)
      {
        if (soldier.id == bolt.source || !(soldier.platingPoints > 0.0f))
        {
          continue;
        }
        const DirectX::XMVECTOR feet = DirectX::XMLoadFloat3(&soldier.feet);
        for (const Box& box : {BodyAt(feet), HeadAt(feet)})
        {
          if (const std::optional<float> meters = RayBoxMeters(from, direction, stepMeters, box); meters.has_value())
          {
            stepMeters = *meters;
            stopped = true;
          }
        }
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
        DirectX::XMStoreFloat3(&impact.position, PointAlong(bolt, bolt.endMeters));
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
      const DirectX::XMVECTOR lift = DirectX::XMVectorSet(0.0f, DASH_STREAK_HEIGHT_METERS, 0.0f, 0.0f);
      const DirectX::XMVECTOR from = DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&seen->feet), lift);
      const DirectX::XMVECTOR to = DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&soldier.feet), lift);
      const float movedMeters = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(to, from)));
      if (movedMeters > SHORTEST_METERS && movedMeters < DASH_TELEPORT_METERS)
      {
        DashStreak streak{.hostile = soldier.id != _own};
        DirectX::XMStoreFloat3(&streak.from, from);
        DirectX::XMStoreFloat3(&streak.to, to);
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
  _outVertices.clear();
  for (const Bolt& bolt : m_bolts)
  {
    if (!bolt.spent && bolt.drawnMeters > 0.0f)
    {
      AppendBolt(_outVertices, bolt);
    }
  }
  for (const Impact& impact : m_impacts)
  {
    AppendImpact(_outVertices, impact);
  }
  for (const Flash& flash : m_flashes)
  {
    AppendFlash(_outVertices, flash);
  }
  for (const Tracer& tracer : m_tracers)
  {
    const float left = 1.0f - std::clamp(tracer.ageSeconds / TRACER_SECONDS, 0.0f, 1.0f);
    const DirectX::XMVECTOR color = DirectX::XMVectorLerp(SLUG_LIGHT.v, SideLight(tracer.hostile), 0.35f);
    // Fainter at the muzzle than where it lands, so that it reads as going somewhere.
    AppendBeam(_outVertices, DirectX::XMLoadFloat3(&tracer.from), DirectX::XMLoadFloat3(&tracer.to),
               Lit(color, TRACER_BRIGHTNESS * left * 0.3f, TRACER_COVER * left * 0.3f),
               Lit(color, TRACER_BRIGHTNESS * left, TRACER_COVER * left), TRACER_HALF_WIDTH_METERS);
  }
  for (const DashStreak& streak : m_dashStreaks)
  {
    AppendDashStreak(_outVertices, streak);
  }
}

} // namespace Game
