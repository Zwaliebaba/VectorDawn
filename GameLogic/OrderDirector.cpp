#include "pch.h"

#include "OrderDirector.h"

#include <DirectXMath.h>

#include "Motion.h"
#include "SiteKit.h"
#include "Vitals.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

// How often the ways to the player are worked out again: three times a second. At a sprint the
// player is under three meters from where they lead, which is about one step of the ground's grid.
constexpr std::uint32_t WAYS_EVERY_TICKS = 10;
// Riflemen stand in groups of this many.
constexpr std::size_t GROUP_RIFLEMEN = 2;
constexpr std::uint16_t MOST_COUNTED = 0xFFFFU;
// Posts (ADR-043). Cover is something on the ground of the pad that rises at least this far over it, and
// a building, which hides a runner, at least this far. A rifleman is posted this far off the back of
// its cover and this far past its side, and its cover stands this far inside the edge of the pad.
constexpr float LOWEST_COVER_METERS = 1.0f;
constexpr float LOWEST_BUILDING_METERS = 2.0f;
constexpr float POST_STAND_OFF_METERS = 1.0f;
constexpr float POST_STEP_OUT_METERS = 1.2f;
constexpr float POST_INSIDE_PAD_METERS = 4.0f;
constexpr float RUNNER_STAND_OFF_METERS = 1.5f;
constexpr std::size_t RUNNERS_IN_A_ROW = 3;
// At a nest the runners stand in packs of at most this many.
constexpr std::size_t PACK_RUNNERS = 4;
// Whoever comes out of a gate stands this far before it, and so does not go straight back.
constexpr float OUT_OF_GATE_METERS = 5.0f;
// The first runner of a printer is made this long after the player has come.
constexpr std::uint32_t FIRST_PRINT_TICKS = 2 * TICKS_PER_SECOND;
// A runner lies this long before its body is printed anew, so that nobody sees it go.
constexpr std::uint32_t LIES_TICKS = 3 * TICKS_PER_SECOND;
constexpr std::uint32_t MOST_MONEY = 0xFFFFFFFFU;
// The pack of a Recover order (ADR-097) comes out around its fabricator, this far from its middle.
constexpr float PACK_RING_METERS = 7.0f;
// A place that is pushed less than this was clear.
constexpr float SAME_PLACE_METERS = 1.0e-3f;
constexpr std::array<std::uint32_t, STRONGEST_ORDER_STRENGTH> PACKS = {4, 6, 9, 12, 16};

constexpr std::array<GarrisonDesc, STRONGEST_ORDER_STRENGTH> GARRISONS = {
  GarrisonDesc{.riflemen = 2, .runners = 0}, GarrisonDesc{.riflemen = 2, .runners = 2}, GarrisonDesc{.riflemen = 3, .runners = 3},
  GarrisonDesc{.riflemen = 4, .runners = 4}, GarrisonDesc{.riflemen = 5, .runners = 6}};
constexpr std::array<GarrisonDesc, STRONGEST_ORDER_STRENGTH> NEST_GARRISONS = {GarrisonDesc{.runners = 3}, GarrisonDesc{.runners = 4},
                                                                               GarrisonDesc{.runners = 6}, GarrisonDesc{.runners = 8},
                                                                               GarrisonDesc{.runners = 10}};

// The ring of each site of the land around its hub.
[[nodiscard]] std::vector<OrderRing> RingsOf(const Arena& _arena)
{
  const Arena::HubDesc hub = _arena.Hub();
  std::vector<OrderRing> rings;
  rings.reserve(_arena.Sites().size());
  for (const Arena::SiteDesc& site : _arena.Sites())
  {
    rings.push_back(IsOnIsland(site.kit) ? OrderRing::Island : RingOf(std::hypot(site.xMeters - hub.xMeters, site.zMeters - hub.zMeters)));
  }
  return rings;
}

// The sites a Recover order can be for: those with a fabricator to release the pack from.
[[nodiscard]] std::vector<std::uint8_t> RecoverSitesOf(const Arena& _arena, const OrderTuning& _tuning)
{
  std::vector<std::uint8_t> sites;
  for (std::size_t index = 0; index < _arena.Sites().size() && index <= 0xFFU; ++index)
  {
    if (PackPlaceOf(_arena, _arena.Sites()[index], _tuning).has_value())
    {
      sites.push_back(static_cast<std::uint8_t>(index));
    }
  }
  return sites;
}

[[nodiscard]] float PointsOf(const Soldier& _soldier) noexcept
{
  return _soldier.vitals.shieldPoints + _soldier.vitals.platingPoints;
}

[[nodiscard]] float XM_CALLCONV FlatMeters(FXMVECTOR _feet, float _xMeters, float _zMeters) noexcept
{
  return std::hypot(XMVectorGetX(_feet) - _xMeters, XMVectorGetZ(_feet) - _zMeters);
}

// At the strength in the middle of an island's range it takes the time it is tuned to, and a point stronger or weaker a fifth
// less or more.
[[nodiscard]] std::uint32_t TicksAtStrength(float _ticks, std::uint8_t _strength) noexcept
{
  return std::max(static_cast<std::uint32_t>(_ticks * (1.0f + 0.2f * (4.0f - static_cast<float>(_strength)))), 1U);
}

// Where somebody comes out of a gate, on the side of it that a place is on.
[[nodiscard]] XMFLOAT2 OutOf(const Arena::GateDesc& _gate, float _towardXMeters, float _towardZMeters) noexcept
{
  // At no quarter turn the way through runs along Z, and at one along X.
  const bool runsAlongX = _gate.quarterTurns % 2U == 1U;
  const float x = runsAlongX ? std::copysign(OUT_OF_GATE_METERS, _towardXMeters - _gate.xMeters) : 0.0f;
  const float z = runsAlongX ? 0.0f : std::copysign(OUT_OF_GATE_METERS, _towardZMeters - _gate.zMeters);
  return {_gate.xMeters + x, _gate.zMeters + z};
}

} // namespace

GarrisonDesc GarrisonOf(std::uint8_t _strength) noexcept
{
  return GARRISONS[std::clamp(_strength, WEAKEST_ORDER_STRENGTH, STRONGEST_ORDER_STRENGTH) - WEAKEST_ORDER_STRENGTH];
}

GarrisonDesc NestGarrisonOf(std::uint8_t _strength) noexcept
{
  return NEST_GARRISONS[std::clamp(_strength, WEAKEST_ORDER_STRENGTH, STRONGEST_ORDER_STRENGTH) - WEAKEST_ORDER_STRENGTH];
}

std::uint32_t PackOf(std::uint8_t _strength) noexcept
{
  return PACKS[std::clamp(_strength, WEAKEST_ORDER_STRENGTH, STRONGEST_ORDER_STRENGTH) - WEAKEST_ORDER_STRENGTH];
}

XMFLOAT2 CasePlaceOf(const Arena& _arena, const Arena::SiteDesc& _site) noexcept
{
  XMFLOAT2 place{_site.xMeters, _site.zMeters};
  float nearestMeters = SITE_PAD_RADIUS_METERS;
  for (const SitePlacement& piece : _arena.Pieces())
  {
    const float meters = std::hypot(piece.xMeters - _site.xMeters, piece.zMeters - _site.zMeters);
    if (piece.kind == SitePieceKind::Case && meters <= nearestMeters)
    {
      place = {piece.xMeters, piece.zMeters};
      nearestMeters = meters;
    }
  }
  return place;
}

std::optional<XMFLOAT2> PackPlaceOf(const Arena& _arena, const Arena::SiteDesc& _site, const OrderTuning& _tuning)
{
  // Nobody carries a case through a gate, and a nest has its own runners.
  if (IsOnIsland(_site.kit) || _site.kit == SiteKitKind::Nest)
  {
    return std::nullopt;
  }
  const XMFLOAT2 from = CasePlaceOf(_arena, _site);
  const float wayX = _arena.Hub().xMeters - from.x;
  const float wayZ = _arena.Hub().zMeters - from.y;
  const float waySquared = wayX * wayX + wayZ * wayZ;
  std::optional<XMFLOAT2> nearest;
  float nearestMeters = _tuning.packFromWayMeters;
  for (const SitePlacement& piece : _arena.Pieces())
  {
    if (piece.kind != SitePieceKind::Fabricator || std::hypot(piece.xMeters - from.x, piece.zMeters - from.y) < _tuning.packFromCaseMeters)
    {
      continue;
    }
    // How far along the way home the fabricator is abreast of, from the case at 0 to the hub at 1.
    const float along = waySquared > 0.0f ? ((piece.xMeters - from.x) * wayX + (piece.zMeters - from.y) * wayZ) / waySquared : 0.0f;
    const float meters = std::hypot(from.x + wayX * along - piece.xMeters, from.y + wayZ * along - piece.zMeters);
    if (along >= _tuning.packAlongWayShare && along <= 1.0f && meters <= nearestMeters)
    {
      nearest = XMFLOAT2{piece.xMeters, piece.zMeters};
      nearestMeters = meters;
    }
  }
  return nearest;
}

OrderDirector::OrderDirector(SoldierId _player, const Arena& _arena, const OrderTuning& _tuning)
  : m_tuning(_tuning),
    m_random(_tuning.seed),
    m_desk(RingsOf(_arena), _tuning.seed, RecoverSitesOf(_arena, _tuning)),
    m_player(_player),
    m_sites(_arena.Sites()),
    m_hub(_arena.Hub()),
    m_start(_arena.Start())
{
  for (const Arena::SiteDesc& site : m_sites)
  {
    m_casePlaces.push_back(CasePlaceOf(_arena, site));
    m_packPlaces.push_back(PackPlaceOf(_arena, site, _tuning));
  }
  for (std::size_t index = 0; m_hub.gate.has_value() && index < m_sites.size(); ++index)
  {
    const Arena::SiteDesc& site = m_sites[index];
    if (IsOnIsland(site.kit) && site.gate.has_value() && !site.feeds.empty())
    {
      m_islands.push_back({.site = index, .gate = *site.gate});
      m_board.gateTrips = FIRST_GATE_TRIPS;
    }
  }
  ShowGate();
  ShowOffers();
}

void OrderDirector::ShowOffers() noexcept
{
  const std::span<const OrderOffer> offers = m_desk.Offers();
  m_board.offerCount = static_cast<std::uint8_t>(offers.size());
  std::ranges::copy(offers, m_board.offers.begin());
}

std::vector<SoldierId> OrderDirector::Garrison() const
{
  std::vector<SoldierId> garrison;
  garrison.reserve(m_riflemenOut + m_runnersOut);
  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    garrison.push_back(m_riflemen[index].id);
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    garrison.push_back(m_runners[index].id);
  }
  return garrison;
}

std::vector<SoldierId> OrderDirector::Bodies() const
{
  std::vector<SoldierId> bodies;
  bodies.reserve(m_riflemen.size() + m_runners.size());
  for (const Guard& guard : m_riflemen)
  {
    bodies.push_back(guard.id);
  }
  for (const Guard& guard : m_runners)
  {
    bodies.push_back(guard.id);
  }
  return bodies;
}

bool OrderDirector::IsAwake(SoldierId _id) const noexcept
{
  const auto isAwake = [this, _id](const std::vector<Guard>& _guards, std::size_t _out)
  {
    for (std::size_t index = 0; index < _out; ++index)
    {
      if (_guards[index].id == _id)
      {
        return static_cast<bool>(m_groupAwake[_guards[index].group]);
      }
    }
    return false;
  };
  return isAwake(m_riflemen, m_riflemenOut) || isAwake(m_runners, m_runnersOut);
}

void OrderDirector::SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept
{
  m_tuning.soldier = _tuning;
  for (SoldierAi& mind : m_minds)
  {
    mind.Retune(_tuning);
  }
}

void OrderDirector::SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept
{
  m_tuning.runner = _tuning;
  for (RunnerAi& mind : m_runnerMinds)
  {
    mind.Retune(_tuning);
  }
}

void OrderDirector::SetMoney(std::uint32_t _money) noexcept
{
  m_board.money = _money;
  ++m_revision;
}

void OrderDirector::ShowGate() noexcept
{
  m_board.gateSite = m_islands.empty() ? std::uint8_t{0} : static_cast<std::uint8_t>(m_islands[m_nextIsland].site);
}

void OrderDirector::SetGate(std::uint8_t _trips, std::uint8_t _nextIsland) noexcept
{
  m_board.gateTrips = std::min(_trips, MOST_GATE_TRIPS);
  m_nextIsland = m_islands.empty() ? std::uint8_t{0} : static_cast<std::uint8_t>(_nextIsland % m_islands.size());
  ShowGate();
  ++m_revision;
}

void OrderDirector::SetModules(ModuleSet _modules, Simulation& _simulation)
{
  m_board.modules = static_cast<ModuleSet>(_modules & EVERY_MODULE);
  _simulation.SetModules(m_player, m_board.modules);
  ++m_revision;
}

bool OrderDirector::Buy(ModuleKind _module, Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (player == nullptr || !IsAlive(player->vitals) || Owns(m_board.modules, _module) || m_board.money < PriceOf(_module))
  {
    return false;
  }
  // As for an order: the server decides whether the player is at the terminal.
  if (FlatMeters(XMLoadFloat3(&player->motion.feet), m_hub.terminalXMeters, m_hub.terminalZMeters) > TERMINAL_REACH_METERS)
  {
    return false;
  }
  m_board.money -= PriceOf(_module);
  SetModules(static_cast<ModuleSet>(m_board.modules | ModuleBit(_module)), _simulation);
  return true;
}

void OrderDirector::GiveWays(WayField&& _ways)
{
  m_ways.emplace(std::move(_ways));
  m_ticksUntilWays = 0;
}

bool OrderDirector::Take(std::size_t _offer, const OrderOffer& _seen, Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (m_board.stage != OrderStage::None || player == nullptr || !IsAlive(player->vitals))
  {
    return false;
  }
  // The server decides whether the player is at the terminal: a client that says so is not believed.
  if (FlatMeters(XMLoadFloat3(&player->motion.feet), m_hub.terminalXMeters, m_hub.terminalZMeters) > TERMINAL_REACH_METERS)
  {
    return false;
  }
  const std::span<const OrderOffer> offers = m_desk.Offers();
  if (_offer >= offers.size() || offers[_offer] != _seen || _seen.site >= m_sites.size())
  {
    return false;
  }
  OrderOffer taken;
  if (!m_desk.Take(_offer, taken))
  {
    return false;
  }
  m_board.active = taken;
  m_board.stage = OrderStage::Out;
  m_orderTicks = 0;
  ShowOffers();
  if (taken.kind == OrderKind::Recover)
  {
    LayCase();
  }
  else
  {
    StandGarrison(_simulation);
  }
  ++m_revision;
  return true;
}

void OrderDirector::LayCase()
{
  // Nobody holds the site: the case lies there, and the pack is not out until it is lifted.
  const XMFLOAT2 place = m_casePlaces[m_board.active.site];
  m_board.caseState = CaseState::AtSite;
  m_board.caseXMeters = place.x;
  m_board.caseZMeters = place.y;
  m_board.packIsOut = false;
  m_board.packXMeters = 0.0f;
  m_board.packZMeters = 0.0f;
  m_riflemenOut = 0;
  m_runnersOut = 0;
  m_standing = 0;
  // Nobody of the pack is posted: whoever is released comes at once.
  m_groupAwake.assign(1, true);
}

bool OrderDirector::HandleCase(bool _lifts, Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (m_board.stage != OrderStage::Out || m_board.active.kind != OrderKind::Recover || player == nullptr || !IsAlive(player->vitals))
  {
    return false;
  }
  const bool isCarried = m_board.caseState == CaseState::Carried;
  if (_lifts)
  {
    // The server decides whether the player is at the case, as it does at the terminal.
    if (isCarried || FlatMeters(XMLoadFloat3(&player->motion.feet), m_board.caseXMeters, m_board.caseZMeters) > CASE_REACH_METERS)
    {
      return false;
    }
    m_board.caseState = CaseState::Carried;
    _simulation.SetCarries(m_player, true);
    // Lifting it raises the alarm, once (Design/04-first-outing.md, section 4).
    if (!m_board.packIsOut)
    {
      ReleasePack(_simulation);
    }
  }
  else
  {
    if (!isCarried)
    {
      return false;
    }
    m_board.caseState = CaseState::Down;
    // Behind the player, clear of its legs, as it comes off its back (ADR-108). With a wall there it lies at the feet.
    const XMVECTOR feet = XMLoadFloat3(&player->motion.feet);
    const XMVECTOR behind = XMVectorSubtract(feet, XMVectorScale(FacingOf(player->command.move.yawRadians), CASE_BEHIND_METERS));
    const bool isClear = XMVectorGetX(XMVector3Length(XMVectorSubtract(_simulation.World().KeepClear(behind), behind))) < SAME_PLACE_METERS;
    const XMVECTOR place = isClear ? behind : feet;
    m_board.caseXMeters = XMVectorGetX(place);
    m_board.caseZMeters = XMVectorGetZ(place);
    _simulation.SetCarries(m_player, false);
  }
  ++m_revision;
  return true;
}

void OrderDirector::ReleasePack(Simulation& _simulation)
{
  const std::size_t site = m_board.active.site;
  // A site without a fabricator gets no such order from the desk. Should one be out all the same, the pack comes from the site.
  const XMFLOAT2 from = m_packPlaces[site].value_or(XMFLOAT2{m_sites[site].xMeters, m_sites[site].zMeters});
  // The client is told, so that it can sound the alarm from there (ADR-109).
  m_board.packIsOut = true;
  m_board.packXMeters = from.x;
  m_board.packZMeters = from.y;
  const std::uint32_t pack = PackOf(m_board.active.strength);
  m_runnersOut = pack;
  m_standing = pack;
  // Half around the fabricator, on the side of it the case is on: its walls are too high for a runner, and one that
  // came out behind them would first have to find its way around.
  const float towardRadians = std::atan2(m_board.caseXMeters - from.x, m_board.caseZMeters - from.y);
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    if (index == m_runners.size())
    {
      (void)AddRunner(_simulation, from.x, from.y);
    }
    m_runnerMinds[index].Reset();
    m_runners[index].downTicks = 0;
    const float bearingRadians = towardRadians + XM_PI * ((static_cast<float>(index) + 0.5f) / static_cast<float>(pack) - 0.5f);
    const XMVECTOR place = _simulation.World().KeepClear(
      XMVectorAdd(XMVectorSet(from.x, 0.0f, from.y, 0.0f), XMVectorScale(FacingOf(bearingRadians), PACK_RING_METERS)));
    Stand(_simulation, m_runners[index], 0, {.xMeters = XMVectorGetX(place), .zMeters = XMVectorGetZ(place), .yawRadians = bearingRadians},
          m_tuning.runner.strength);
  }
}

void OrderDirector::StepRecover(Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  const bool playerIsThere = player != nullptr && IsAlive(player->vitals);
  // The order is done when the case is carried into the hub. As with any order that comes home the player is
  // mended and not restored: it is walking.
  if (playerIsThere && m_board.caseState == CaseState::Carried &&
      FlatMeters(XMLoadFloat3(&player->motion.feet), m_hub.xMeters, m_hub.zMeters) <= HUB_RADIUS_METERS)
  {
    End(OrderEnding::Completed, _simulation);
    _simulation.Mend(m_player);
    return;
  }
  CountStanding(_simulation, m_runners, m_runnersOut);
  // The pack comes for whoever took the case, whether it is carried or lies somewhere.
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_runners[index].id);
    if (body != nullptr && IsAlive(body->vitals))
    {
      _simulation.Command(body->id, m_runnerMinds[index].Think(*body, player, m_random));
    }
  }
}

std::vector<Box> OrderDirector::CoverOf(const Simulation& _simulation, const Arena::SiteDesc& _site)
{
  // What stands on the pad and rises over it far enough to stand behind, with its post still on the pad.
  std::vector<Box> cover;
  for (const Box& box : _simulation.World().Cover())
  {
    const float middleX = (box.min.x + box.max.x) * 0.5f;
    const float middleZ = (box.min.z + box.max.z) * 0.5f;
    const bool isOnThePad = std::hypot(middleX - _site.xMeters, middleZ - _site.zMeters) <= SITE_PAD_RADIUS_METERS - POST_INSIDE_PAD_METERS;
    const bool standsOnTheGround = box.min.y <= _site.padMeters + 0.5f && box.max.y >= _site.padMeters + LOWEST_COVER_METERS;
    if (isOnThePad && standsOnTheGround)
    {
      cover.push_back(box);
    }
  }
  // Any of it is as good as any other, so which is manned changes from one order to the next.
  for (std::size_t index = cover.size(); index > 1; --index)
  {
    const auto other = std::min(static_cast<std::size_t>(m_random.Unit() * static_cast<float>(index)), index - 1);
    std::swap(cover[index - 1], cover[other]);
  }
  return cover;
}

void OrderDirector::Stand(Simulation& _simulation, Guard& _guard, std::size_t _group, const Post& _post, float _strength)
{
  _guard.group = _group;
  _guard.postXMeters = _post.xMeters;
  _guard.postZMeters = _post.zMeters;
  _simulation.Place(_guard.id, _guard.postXMeters, _guard.postZMeters);
  _simulation.Restore(_guard.id, _strength);
  // It looks out, and does nothing else until it is woken.
  SoldierCommand idle;
  idle.move.yawRadians = _post.yawRadians;
  _simulation.Command(_guard.id, idle);
  const Soldier* body = _simulation.Find(_guard.id);
  _guard.pointsLastTick = body != nullptr ? PointsOf(*body) : 0.0f;
}

void OrderDirector::StandGarrison(Simulation& _simulation)
{
  const Arena::SiteDesc& site = m_sites[m_board.active.site];
  const bool isNest = site.kit == SiteKitKind::Nest;
  const GarrisonDesc garrison = isNest ? NestGarrisonOf(m_board.active.strength) : GarrisonOf(m_board.active.strength);
  const std::size_t rifleGroups = (garrison.riflemen + GROUP_RIFLEMEN - 1) / GROUP_RIFLEMEN;
  // The runners of a site are one group, and those of a nest a group for each pack.
  const std::size_t packs = isNest ? (garrison.runners + PACK_RUNNERS - 1) / PACK_RUNNERS : std::min<std::size_t>(garrison.runners, 1);
  const std::size_t groups = rifleGroups + packs;
  m_groupAwake.assign(groups, false);
  m_riflemenOut = garrison.riflemen;
  m_runnersOut = garrison.runners;
  m_standing = garrison.riflemen + garrison.runners;

  const std::vector<Box> cover = CoverOf(_simulation, site);
  const XMVECTOR siteMiddle = XMVectorSet(site.xMeters, 0.0f, site.zMeters, 0.0f);
  const float firstBearingRadians = m_random.Unit() * XM_2PI;
  // The way out of the site past a box, and how far the box reaches along and across that way.
  struct Side
  {
    XMFLOAT3 middle{};
    XMFLOAT3 outward{};
    float reachOut = 0.0f;
    float reachAcross = 0.0f;
  };
  const auto sideOf = [](const Box& _box, FXMVECTOR _away)
  {
    Side side;
    const XMVECTOR middle = XMVectorSet((_box.min.x + _box.max.x) * 0.5f, 0.0f, (_box.min.z + _box.max.z) * 0.5f, 0.0f);
    const XMVECTOR toward = XMVectorSetY(XMVectorSubtract(middle, _away), 0.0f);
    const float meters = XMVectorGetX(XMVector3Length(toward));
    // A box in the very middle of the site looks out along +Z, which is as good as any way.
    const XMVECTOR outward = meters > 0.5f ? XMVectorScale(toward, 1.0f / meters) : g_XMIdentityR2;
    const XMVECTOR across = AcrossOf(outward);
    const float halfX = (_box.max.x - _box.min.x) * 0.5f;
    const float halfZ = (_box.max.z - _box.min.z) * 0.5f;
    XMStoreFloat3(&side.middle, middle);
    XMStoreFloat3(&side.outward, outward);
    side.reachOut = std::fabs(XMVectorGetX(outward)) * halfX + std::fabs(XMVectorGetZ(outward)) * halfZ;
    side.reachAcross = std::fabs(XMVectorGetX(across)) * halfX + std::fabs(XMVectorGetZ(across)) * halfZ;
    return side;
  };
  const auto postAt = [](const Side& _side, float _outMeters, float _acrossMeters)
  {
    const XMVECTOR outward = XMLoadFloat3(&_side.outward);
    const XMVECTOR place = XMVectorAdd(XMVectorAdd(XMLoadFloat3(&_side.middle), XMVectorScale(outward, _outMeters)),
                                       XMVectorScale(AcrossOf(outward), _acrossMeters));
    return Post{.xMeters = XMVectorGetX(place),
                .zMeters = XMVectorGetZ(place),
                .yawRadians = std::atan2(XMVectorGetX(outward), XMVectorGetZ(outward))};
  };
  // Where a site has no cover, on a ring around its middle as the first garrisons stood.
  const auto ringPost = [&](std::size_t _group, std::size_t _place, std::size_t _groupSize)
  {
    const float bearingRadians = firstBearingRadians + XM_2PI * static_cast<float>(_group) / static_cast<float>(groups);
    const XMVECTOR outward = FacingOf(bearingRadians);
    const float alongRow = (static_cast<float>(_place) - static_cast<float>(_groupSize - 1) * 0.5f) * m_tuning.spacingMeters;
    const XMVECTOR place =
      XMVectorAdd(XMVectorAdd(siteMiddle, XMVectorScale(outward, m_tuning.ringMeters)), XMVectorScale(AcrossOf(outward), alongRow));
    return Post{.xMeters = XMVectorGetX(place), .zMeters = XMVectorGetZ(place), .yawRadians = bearingRadians};
  };

  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    if (index == m_riflemen.size())
    {
      AddRifleman(_simulation, site);
    }
    // The two of a group stand at the two ends of one piece of cover, behind it as the world outside
    // the site sees it and a step past its side, so that they see out and are one step from its shadow.
    const float flank = index % GROUP_RIFLEMEN == 0 ? 1.0f : -1.0f;
    m_minds[index].SetFlank(flank);
    m_minds[index].LeaveCover();
    m_minds[index].Reset();
    const std::size_t group = index / GROUP_RIFLEMEN;
    const std::size_t groupSize = std::min(GROUP_RIFLEMEN, m_riflemenOut - group * GROUP_RIFLEMEN);
    Post post = ringPost(group, index % GROUP_RIFLEMEN, groupSize);
    if (!cover.empty())
    {
      const Box& box = cover[group % cover.size()];
      const Side side = sideOf(box, siteMiddle);
      post = postAt(side, -(side.reachOut + POST_STAND_OFF_METERS), flank * (side.reachAcross + POST_STEP_OUT_METERS));
      m_minds[index].HoldCover(box);
    }
    Stand(_simulation, m_riflemen[index], group, post, m_tuning.soldier.strength);
  }

  // The runners wait behind the largest building of the site, on the side the hub does not see. A nest hides nobody.
  const Box* building = nullptr;
  float largestSquareMeters = 0.0f;
  for (const Box& box : cover)
  {
    const float squareMeters = (box.max.x - box.min.x) * (box.max.z - box.min.z);
    if (!isNest && box.max.y >= site.padMeters + LOWEST_BUILDING_METERS && squareMeters > largestSquareMeters)
    {
      building = &box;
      largestSquareMeters = squareMeters;
    }
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    if (index == m_runners.size())
    {
      (void)AddRunner(_simulation, site.xMeters, site.zMeters);
    }
    m_runnerMinds[index].Reset();
    // One to each pack in turn, so that no pack is more than one larger than another.
    const std::size_t pack = index % packs;
    Post post = ringPost(rifleGroups + pack, index / packs, (m_runnersOut - pack + packs - 1) / packs);
    if (building != nullptr)
    {
      // Seen from the hub: rows of three behind the building, the first a step and a half off its wall.
      const Side side = sideOf(*building, XMVectorSet(m_hub.xMeters, 0.0f, m_hub.zMeters, 0.0f));
      const std::size_t rowOfIt = index / RUNNERS_IN_A_ROW;
      const float row = static_cast<float>(rowOfIt);
      const float place = static_cast<float>(index % RUNNERS_IN_A_ROW) - static_cast<float>(RUNNERS_IN_A_ROW - 1) * 0.5f;
      post = postAt(side, side.reachOut + RUNNER_STAND_OFF_METERS + row * m_tuning.spacingMeters, place * m_tuning.spacingMeters);
    }
    else
    {
      // Around the middle of a site there may be a wall just there.
      const XMVECTOR clear = _simulation.World().KeepClear(XMVectorSet(post.xMeters, site.padMeters, post.zMeters, 0.0f));
      post.xMeters = XMVectorGetX(clear);
      post.zMeters = XMVectorGetZ(clear);
    }
    Stand(_simulation, m_runners[index], rifleGroups + pack, post, m_tuning.runner.strength);
  }
}

void OrderDirector::Dismiss(Simulation& _simulation)
{
  // Whoever of the garrison still stands is taken out of the fight where it was posted, so that nobody
  // follows the player into the next order. The bodies are stood up again for the next garrison.
  const auto dismiss = [&_simulation](const std::vector<Guard>& _guards)
  {
    for (const Guard& guard : _guards)
    {
      const Soldier* body = _simulation.Find(guard.id);
      if (body != nullptr && IsAlive(body->vitals))
      {
        _simulation.Place(guard.id, guard.postXMeters, guard.postZMeters);
        _simulation.Restore(guard.id, 0.0f);
      }
      _simulation.Command(guard.id, {});
    }
  };
  dismiss(m_riflemen);
  dismiss(m_runners);
  m_riflemenOut = 0;
  m_runnersOut = 0;
  m_groupAwake.clear();
  m_standing = 0;
}

std::optional<OrderOffer> OrderDirector::FurtherOrder() const noexcept
{
  // The nearest other site: pressing on is a walk on from here, not a walk across the land.
  const Arena::SiteDesc& here = m_sites[m_board.active.site];
  std::optional<std::size_t> nearest;
  float nearestMeters = 0.0f;
  for (std::size_t index = 0; index < m_sites.size(); ++index)
  {
    const float meters = std::hypot(m_sites[index].xMeters - here.xMeters, m_sites[index].zMeters - here.zMeters);
    // Nobody walks to an island.
    if (index != m_board.active.site && !IsOnIsland(m_sites[index].kit) && (!nearest.has_value() || meters < nearestMeters))
    {
      nearest = index;
      nearestMeters = meters;
    }
  }
  if (!nearest.has_value())
  {
    return std::nullopt;
  }
  // One point stronger than the order that is done, where there is a stronger, and paid one and a half times.
  const auto strength = static_cast<std::uint8_t>(std::min<std::uint32_t>(m_board.active.strength + 1U, STRONGEST_ORDER_STRENGTH));
  return OrderOffer{.kind = OrderKind::Clear,
                    .site = static_cast<std::uint8_t>(*nearest),
                    .strength = strength,
                    .reward = static_cast<std::uint16_t>(strength * PRESS_ON_REWARD_PER_STRENGTH)};
}

bool OrderDirector::PressOn(const OrderOffer& _seen, Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (m_board.stage != OrderStage::Homeward || !m_board.hasFurther || m_board.further != _seen || player == nullptr ||
      !IsAlive(player->vitals))
  {
    return false;
  }
  Dismiss(_simulation);
  m_board.carried = m_board.active.reward;
  m_board.active = m_board.further;
  m_board.hasFurther = false;
  m_board.further = {};
  m_board.stage = OrderStage::Out;
  m_board.pressesTaken = static_cast<std::uint16_t>(std::min<std::uint32_t>(m_board.pressesTaken + 1U, MOST_COUNTED));
  // The further order has its own fifteen minutes.
  m_orderTicks = 0;
  StandGarrison(_simulation);
  ++m_revision;
  return true;
}

void OrderDirector::End(OrderEnding _ending, Simulation& _simulation)
{
  Dismiss(_simulation);

  // The order pays at the hub, and only when it is brought home (Design/04-first-outing.md, section 6).
  // With an order that was pressed on from, both are paid there or neither is.
  const std::uint32_t orders = m_board.carried > 0 ? 2U : 1U;
  m_board.lastPay =
    _ending == OrderEnding::Completed ? static_cast<std::uint16_t>(m_board.active.reward + m_board.carried) : std::uint16_t{0};
  m_board.money += std::min<std::uint32_t>(m_board.lastPay, MOST_MONEY - m_board.money);
  if (_ending == OrderEnding::Completed && m_clearedFar && !m_islands.empty())
  {
    m_board.gateTrips = static_cast<std::uint8_t>(std::min<std::uint32_t>(m_board.gateTrips + 1U, MOST_GATE_TRIPS));
  }
  m_clearedFar = false;
  m_board.caseState = CaseState::None;
  m_board.caseXMeters = 0.0f;
  m_board.caseZMeters = 0.0f;
  m_board.packIsOut = false;
  m_board.packXMeters = 0.0f;
  m_board.packZMeters = 0.0f;
  _simulation.SetCarries(m_player, false);
  m_board.feedsDone = 0;
  m_board.feedsAtRisk = 0;
  m_board.workQuarters = 0;
  m_board.stage = OrderStage::None;
  m_board.active = {};
  m_board.hasFurther = false;
  m_board.further = {};
  m_board.carried = 0;
  m_board.lastEnding = _ending;
  std::uint16_t& count = _ending == OrderEnding::Completed ? m_board.completed : m_board.failed;
  count = static_cast<std::uint16_t>(std::min<std::uint32_t>(count + orders, MOST_COUNTED));
  ++m_revision;
}

void OrderDirector::StepPlayer(Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (player == nullptr || IsAlive(player->vitals))
  {
    m_playerDownTicks = 0;
    return;
  }
  if (m_playerDownTicks == 0)
  {
    ++m_playerDeaths;
    // Dying fails the order (Design/04-first-outing.md, section 6).
    if (m_board.stage != OrderStage::None)
    {
      End(OrderEnding::Failed, _simulation);
    }
  }
  if (++m_playerDownTicks > m_tuning.playerRespawnTicks)
  {
    // The player reappears at the hub, whole.
    _simulation.Place(m_player, m_start.xMeters, m_start.zMeters);
    _simulation.Restore(m_player);
    m_playerDownTicks = 0;
  }
}

void OrderDirector::WakeGroups(const Simulation& _simulation, const Soldier* _player)
{
  const bool playerIsThere = _player != nullptr && IsAlive(_player->vitals);
  const XMVECTOR playerFeet = playerIsThere ? XMLoadFloat3(&_player->motion.feet) : XMVectorZero();
  bool riflemanWasHit = false;
  const auto look = [&](std::vector<Guard>& _guards, std::size_t _out, float _wakeMeters, bool _areRiflemen)
  {
    for (std::size_t index = 0; index < _out; ++index)
    {
      Guard& guard = _guards[index];
      const Soldier* body = _simulation.Find(guard.id);
      if (body == nullptr)
      {
        continue;
      }
      const float points = PointsOf(*body);
      const bool wasHit = points < guard.pointsLastTick;
      guard.pointsLastTick = points;
      const bool seesPlayer =
        playerIsThere && IsAlive(body->vitals) && FlatMeters(playerFeet, body->motion.feet.x, body->motion.feet.z) <= _wakeMeters;
      if (wasHit || seesPlayer)
      {
        m_groupAwake[guard.group] = true;
      }
      riflemanWasHit = riflemanWasHit || (wasHit && _areRiflemen);
    }
  };
  look(m_riflemen, m_riflemenOut, m_tuning.wakeMeters, true);
  const bool isNest = m_sites[m_board.active.site].kit == SiteKitKind::Nest;
  look(m_runners, m_runnersOut, isNest ? m_tuning.packWakeMeters : m_tuning.runnerWakeMeters, false);
  // A shot that lands on one rifleman is heard by all of them, however far off it was fired: they
  // take to their cover and nobody else is caught standing. The runners stay where they wait.
  if (riflemanWasHit)
  {
    for (std::size_t index = 0; index < m_riflemenOut; ++index)
    {
      m_groupAwake[m_riflemen[index].group] = true;
    }
  }
}

void OrderDirector::LeadWays(const Simulation& _simulation, const Soldier& _player)
{
  if (!m_ways.has_value())
  {
    m_ways.emplace(_simulation.World());
    m_ticksUntilWays = 0;
  }
  if (m_ticksUntilWays == 0)
  {
    m_ways->LeadTo(XMLoadFloat3(&_player.motion.feet));
    m_ticksUntilWays = WAYS_EVERY_TICKS;
  }
  --m_ticksUntilWays;
}

void OrderDirector::StepGates(Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (m_islands.empty() || !m_hub.gate.has_value() || player == nullptr || !IsAlive(player->vitals))
  {
    return;
  }
  const XMVECTOR feet = XMLoadFloat3(&player->motion.feet);
  // The gate of a station is dead for as long as its order is out, and that of a printer never.
  const bool isWayBackOpen = m_board.active.kind != OrderKind::Restart || m_board.stage != OrderStage::Out;
  const bool isInIslandGate = std::ranges::any_of(
    m_islands, [&](const Island& _island) { return FlatMeters(feet, _island.gate.xMeters, _island.gate.zMeters) <= GATE_REACH_METERS; });
  if (isInIslandGate && isWayBackOpen)
  {
    // Back at the hub, on the side of the gate the hub's middle is on. The order is done, or was left undone.
    const XMFLOAT2 out = OutOf(*m_hub.gate, m_hub.xMeters, m_hub.zMeters);
    _simulation.Place(m_player, out.x, out.y);
    if (m_board.stage != OrderStage::None)
    {
      const bool isDone = m_board.stage == OrderStage::Homeward;
      End(isDone ? OrderEnding::Completed : OrderEnding::Failed, _simulation);
      if (isDone)
      {
        _simulation.Mend(m_player);
      }
    }
    return;
  }
  if (m_board.stage != OrderStage::None || m_board.gateTrips == 0 ||
      FlatMeters(feet, m_hub.gate->xMeters, m_hub.gate->zMeters) > GATE_REACH_METERS)
  {
    return;
  }
  Jump(_simulation);
}

void OrderDirector::Jump(Simulation& _simulation)
{
  const auto [site, gate] = m_islands[m_nextIsland];
  const Arena::SiteDesc& island = m_sites[site];
  --m_board.gateTrips;
  const StrengthRange strengths = StrengthsOf(OrderRing::Island);
  const std::uint32_t choices = strengths.strongest - strengths.weakest + 1U;
  const auto strength = static_cast<std::uint8_t>(strengths.weakest + m_random.Next() % choices);
  m_board.active = {.kind = island.kit == SiteKitKind::Station ? OrderKind::Restart : OrderKind::Shutdown,
                    .site = static_cast<std::uint8_t>(site),
                    .strength = strength,
                    .reward = static_cast<std::uint16_t>(strength * REWARD_PER_STRENGTH)};
  m_board.stage = OrderStage::Out;
  m_board.feedsDone = 0;
  m_board.feedsAtRisk = 0;
  m_board.workQuarters = 0;
  m_orderTicks = 0;
  m_workTicks = 0;
  m_shutTicks.fill(0);
  m_errandFeed.reset();
  m_nextGoesForFeeds = true;
  m_ticksUntilPrint = FIRST_PRINT_TICKS;
  m_riflemenOut = 0;
  m_runnersOut = 0;
  m_standing = 0;
  // Nobody is posted here: whoever is stood up comes at once.
  m_groupAwake.assign(1, true);
  // The next trip goes to the next island.
  m_nextIsland = static_cast<std::uint8_t>((m_nextIsland + 1U) % m_islands.size());
  ShowGate();
  const XMFLOAT2 out = OutOf(gate, island.xMeters, island.zMeters);
  _simulation.Place(m_player, out.x, out.y);
  ++m_revision;
}

void OrderDirector::StepWork(const Soldier* _player, std::uint32_t _ticks)
{
  const std::vector<Arena::FeedDesc>& feeds = m_sites[m_board.active.site].feeds;
  std::optional<std::size_t> atHand;
  if (_player != nullptr && IsAlive(_player->vitals))
  {
    for (std::size_t index = 0; index < feeds.size(); ++index)
    {
      const bool isDone = (m_board.feedsDone >> index & 1U) != 0;
      if (!isDone && FlatMeters(XMLoadFloat3(&_player->motion.feet), feeds[index].xMeters, feeds[index].zMeters) <= FEED_REACH_METERS)
      {
        atHand = index;
      }
    }
  }
  // Another feed than a tick ago, or none, begins from nothing.
  if (!atHand.has_value() || *atHand != m_feedAtHand)
  {
    m_workTicks = 0;
  }
  if (atHand.has_value())
  {
    m_feedAtHand = *atHand;
    ++m_workTicks;
  }
  if (atHand.has_value() && m_workTicks >= _ticks)
  {
    m_board.feedsDone = static_cast<std::uint8_t>(m_board.feedsDone | 1U << *atHand);
    m_workTicks = 0;
    ++m_revision;
    if (static_cast<std::size_t>(std::popcount(m_board.feedsDone)) == feeds.size())
    {
      m_board.stage = OrderStage::Homeward;
    }
  }
  const auto quarters = static_cast<std::uint8_t>(m_workTicks * WORK_QUARTERS / std::max(_ticks, 1U));
  if (quarters != m_board.workQuarters)
  {
    m_board.workQuarters = quarters;
    ++m_revision;
  }
}

void OrderDirector::AddRifleman(Simulation& _simulation, const Arena::SiteDesc& _site)
{
  m_riflemen.push_back({.id = _simulation.Spawn(_site.xMeters, _site.zMeters, 0.0f)});
  _simulation.SetGivesWay(m_riflemen.back().id, true);
  m_minds.emplace_back(m_tuning.soldier);
}

std::size_t OrderDirector::AddRunner(Simulation& _simulation, float _xMeters, float _zMeters)
{
  m_runners.push_back({.id = _simulation.Spawn(_xMeters, _zMeters, 0.0f, BodyKind::Runner)});
  _simulation.SetGivesWay(m_runners.back().id, true);
  m_runnerMinds.emplace_back(m_tuning.runner);
  return m_runners.size() - 1;
}

void OrderDirector::CountStanding(const Simulation& _simulation, std::vector<Guard>& _guards, std::size_t _out)
{
  m_standing = 0;
  for (std::size_t index = 0; index < _out; ++index)
  {
    const Soldier* body = _simulation.Find(_guards[index].id);
    const bool stands = body != nullptr && IsAlive(body->vitals);
    m_standing += stands ? 1U : 0U;
    _guards[index].downTicks = stands ? 0 : _guards[index].downTicks + 1;
  }
}

std::size_t OrderDirector::NextBody(const std::vector<Guard>& _guards, std::size_t _out) noexcept
{
  for (std::size_t index = 0; index < _out; ++index)
  {
    if (_guards[index].downTicks >= LIES_TICKS)
    {
      return index;
    }
  }
  return _out;
}

OrderDirector::Post OrderDirector::DoorstepOf(const Simulation& _simulation, const Arena::SiteDesc& _site)
{
  // Never quite where the last one came out.
  const XMVECTOR clear =
    _simulation.World().KeepClear(XMVectorSet(_site.xMeters + (m_random.Unit() - 0.5f) * m_tuning.spacingMeters, _site.padMeters,
                                              _site.zMeters + (m_random.Unit() - 0.5f) * m_tuning.spacingMeters, 0.0f));
  return {.xMeters = XMVectorGetX(clear), .zMeters = XMVectorGetZ(clear)};
}

void OrderDirector::Print(Simulation& _simulation)
{
  const Arena::SiteDesc& site = m_sites[m_board.active.site];
  std::size_t body = NextBody(m_runners, m_runnersOut);
  if (body == m_runners.size())
  {
    body = AddRunner(_simulation, site.xMeters, site.zMeters);
  }
  m_runnersOut = std::max(m_runnersOut, body + 1);
  m_runnerMinds[body].Reset();
  m_runners[body].downTicks = 0;
  Stand(_simulation, m_runners[body], 0, DoorstepOf(_simulation, site), m_tuning.runner.strength);
}

void OrderDirector::StepPrinter(Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  CountStanding(_simulation, m_runners, m_runnersOut);
  if (m_board.stage == OrderStage::Out)
  {
    StepWork(player, m_tuning.cutTicks);
  }
  // A printer that is stopped makes nobody, and those it made come on.
  if (m_board.stage == OrderStage::Out)
  {
    m_ticksUntilPrint -= m_ticksUntilPrint > 0 ? 1U : 0U;
    if (m_ticksUntilPrint == 0 && m_standing < m_tuning.mostPrinted)
    {
      Print(_simulation);
      ++m_standing;
      const float slower = 1.0f + m_tuning.slowerPerCut * static_cast<float>(std::popcount(m_board.feedsDone));
      m_ticksUntilPrint = TicksAtStrength(static_cast<float>(m_tuning.printTicks) * slower, m_board.active.strength);
      // Making a body may have moved the others.
      player = _simulation.Find(m_player);
    }
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_runners[index].id);
    if (body != nullptr && IsAlive(body->vitals))
    {
      _simulation.Command(body->id, m_runnerMinds[index].Think(*body, player, m_random));
    }
  }
}

void OrderDirector::StepShutting(const Simulation& _simulation)
{
  const std::vector<Arena::FeedDesc>& feeds = m_sites[m_board.active.site].feeds;
  std::uint8_t atRisk = 0;
  for (std::size_t feed = 0; feed < feeds.size(); ++feed)
  {
    bool isAtHand = false;
    for (std::size_t index = 0; index < m_riflemenOut && !isAtHand; ++index)
    {
      const Soldier* body = _simulation.Find(m_riflemen[index].id);
      isAtHand = body != nullptr && IsAlive(body->vitals) &&
                 FlatMeters(XMLoadFloat3(&body->motion.feet), feeds[feed].xMeters, feeds[feed].zMeters) <= FEED_REACH_METERS;
    }
    const auto bit = static_cast<std::uint8_t>(1U << feed);
    if (!isAtHand || (m_board.feedsDone & bit) == 0)
    {
      m_shutTicks[feed] = 0;
      continue;
    }
    if (++m_shutTicks[feed] >= m_tuning.shutTicks)
    {
      m_board.feedsDone = static_cast<std::uint8_t>(m_board.feedsDone & ~bit);
      m_shutTicks[feed] = 0;
      ++m_revision;
      continue;
    }
    atRisk = static_cast<std::uint8_t>(atRisk | bit);
  }
  if (atRisk != m_board.feedsAtRisk)
  {
    m_board.feedsAtRisk = atRisk;
    ++m_revision;
  }
}

void OrderDirector::PostSoldier(Simulation& _simulation)
{
  const Arena::SiteDesc& site = m_sites[m_board.active.site];
  const std::size_t body = NextBody(m_riflemen, m_riflemenOut);
  if (body == m_riflemen.size())
  {
    AddRifleman(_simulation, site);
  }
  m_riflemenOut = std::max(m_riflemenOut, body + 1);
  m_minds[body].SetFlank(body % 2 == 0 ? 1.0f : -1.0f);
  m_minds[body].LeaveCover();
  m_minds[body].Reset();
  m_riflemen[body].downTicks = 0;
  m_riflemen[body].goesForFeeds = m_nextGoesForFeeds;
  m_nextGoesForFeeds = !m_nextGoesForFeeds;
  Stand(_simulation, m_riflemen[body], 0, DoorstepOf(_simulation, site), m_tuning.soldier.strength);
}

std::optional<SoldierErrand> OrderDirector::LeadErrand(const Simulation& _simulation)
{
  const Arena::SiteDesc& site = m_sites[m_board.active.site];
  const auto runs = [this](std::size_t _feed) { return (m_board.feedsDone >> _feed & 1U) != 0; };
  if (m_board.stage != OrderStage::Out || m_board.feedsDone == 0)
  {
    m_errandFeed.reset();
    return std::nullopt;
  }
  if (!m_errandFeed.has_value() || !runs(*m_errandFeed))
  {
    // Any of those that run, so that the player cannot know which. All of them go for the same one until it is off.
    std::vector<std::size_t> running;
    for (std::size_t feed = 0; feed < site.feeds.size(); ++feed)
    {
      if (runs(feed))
      {
        running.push_back(feed);
      }
    }
    const std::size_t chosen = running[m_random.Next() % running.size()];
    m_errandFeed = chosen;
    // They stop beside it, on the side they come from.
    constexpr float BESIDE_METERS = 2.6f;
    const Arena::FeedDesc& feed = site.feeds[chosen];
    const XMVECTOR middle = XMVectorSet(feed.xMeters, site.padMeters, feed.zMeters, 0.0f);
    const XMVECTOR toSite = XMVector3Normalize(XMVectorSubtract(XMVectorSet(site.xMeters, site.padMeters, site.zMeters, 0.0f), middle));
    const XMVECTOR place = _simulation.World().KeepClear(XMVectorAdd(middle, XMVectorScale(toSite, BESIDE_METERS)));
    XMStoreFloat3(&m_errandPlace, place);
    if (!m_errandWays.has_value())
    {
      // The same land as the ways to the player, which take tens of milliseconds to make and little to copy.
      m_errandWays = m_ways.has_value() ? m_ways : std::optional<WayField>(std::in_place, _simulation.World());
    }
    m_errandWays->LeadTo(place);
  }
  return SoldierErrand{.place = m_errandPlace, .reachMeters = 0.5f, .ways = &*m_errandWays};
}

void OrderDirector::StepStation(Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  CountStanding(_simulation, m_riflemen, m_riflemenOut);
  if (m_board.stage == OrderStage::Out)
  {
    // Before the player starts anything, so that a generator which is shut off in this tick does not count as running.
    StepShutting(_simulation);
    StepWork(player, m_tuning.startTicks);
    if (m_board.stage == OrderStage::Homeward)
    {
      // The gate is open, and stays open: the generators have done what they were needed for.
      m_board.feedsAtRisk = 0;
    }
  }
  // While the gate is dead the station stands up soldiers without end, as many at a time as the order is strong.
  if (m_board.stage == OrderStage::Out)
  {
    m_ticksUntilPrint -= m_ticksUntilPrint > 0 ? 1U : 0U;
    if (m_ticksUntilPrint == 0 && m_standing < m_board.active.strength)
    {
      PostSoldier(_simulation);
      ++m_standing;
      m_ticksUntilPrint = TicksAtStrength(static_cast<float>(m_tuning.reliefTicks), m_board.active.strength);
      // Standing a body up may have moved the others.
      player = _simulation.Find(m_player);
    }
  }
  const std::optional<SoldierErrand> errand = LeadErrand(_simulation);
  if (m_standing > 0 && player != nullptr && IsAlive(player->vitals))
  {
    LeadWays(_simulation, *player);
  }
  const WayField* ways = m_ways.has_value() ? &*m_ways : nullptr;
  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_riflemen[index].id);
    if (body != nullptr && IsAlive(body->vitals))
    {
      const SoldierErrand* sent = errand.has_value() && m_riflemen[index].goesForFeeds ? &*errand : nullptr;
      _simulation.Command(body->id, m_minds[index].Think(_simulation.World(), *body, player, m_random, ways, sent));
    }
  }
}

void OrderDirector::Step(Simulation& _simulation)
{
  StepPlayer(_simulation);
  StepGates(_simulation);
  if (m_board.stage == OrderStage::None)
  {
    return;
  }
  if (++m_orderTicks > m_tuning.limitTicks)
  {
    End(OrderEnding::Failed, _simulation);
    return;
  }

  if (m_board.active.kind == OrderKind::Shutdown)
  {
    StepPrinter(_simulation);
    return;
  }
  if (m_board.active.kind == OrderKind::Restart)
  {
    StepStation(_simulation);
    return;
  }
  if (m_board.active.kind == OrderKind::Recover)
  {
    StepRecover(_simulation);
    return;
  }

  const Soldier* player = _simulation.Find(m_player);
  const bool playerIsThere = player != nullptr && IsAlive(player->vitals);
  if (m_board.stage == OrderStage::Homeward)
  {
    // The order is done when the player walks back into the hub, and is made whole there. Mended and
    // not restored: the player is walking, and is not to be stopped for it.
    if (playerIsThere && FlatMeters(XMLoadFloat3(&player->motion.feet), m_hub.xMeters, m_hub.zMeters) <= HUB_RADIUS_METERS)
    {
      End(OrderEnding::Completed, _simulation);
      _simulation.Mend(m_player);
    }
    return;
  }

  WakeGroups(_simulation, player);

  m_standing = 0;
  bool riflemanAwake = false;
  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_riflemen[index].id);
    const bool stands = body != nullptr && IsAlive(body->vitals);
    m_standing += stands ? 1U : 0U;
    riflemanAwake = riflemanAwake || (stands && m_groupAwake[m_riflemen[index].group]);
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_runners[index].id);
    m_standing += body != nullptr && IsAlive(body->vitals) ? 1U : 0U;
  }
  if (m_standing == 0)
  {
    m_board.stage = OrderStage::Homeward;
    const Arena::SiteDesc& site = m_sites[m_board.active.site];
    m_clearedFar = m_clearedFar || RingOf(std::hypot(site.xMeters - m_hub.xMeters, site.zMeters - m_hub.zMeters)) == OrderRing::Far;
    // One more order is offered from here, once: an order that was pressed on to is not pressed on from.
    if (const std::optional<OrderOffer> further = m_board.carried == 0 ? FurtherOrder() : std::nullopt)
    {
      m_board.hasFurther = true;
      m_board.further = *further;
      m_board.pressOffers = static_cast<std::uint16_t>(std::min<std::uint32_t>(m_board.pressOffers + 1U, MOST_COUNTED));
    }
    ++m_revision;
    return;
  }

  if (riflemanAwake && playerIsThere)
  {
    LeadWays(_simulation, *player);
  }
  const WayField* ways = m_ways.has_value() ? &*m_ways : nullptr;
  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_riflemen[index].id);
    if (body != nullptr && IsAlive(body->vitals) && m_groupAwake[m_riflemen[index].group])
    {
      _simulation.Command(body->id, m_minds[index].Think(_simulation.World(), *body, player, m_random, ways));
    }
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_runners[index].id);
    if (body != nullptr && IsAlive(body->vitals) && m_groupAwake[m_runners[index].group])
    {
      _simulation.Command(body->id, m_runnerMinds[index].Think(*body, player, m_random));
    }
  }
}

} // namespace Game
