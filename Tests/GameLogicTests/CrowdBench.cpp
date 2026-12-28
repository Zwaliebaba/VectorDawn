#include "pch.h"

#include "CrowdBench.h"

#include "CombatEvent.h"
#include "EntityGrid.h"
#include "GameServer.h"
#include "Interest.h"
#include "LoopbackTransport.h"
#include "Motion.h"
#include "Protocol.h"
#include "Random.h"
#include "SnapshotDecoder.h"
#include "SnapshotEncoder.h"
#include "WayField.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <memory>
#include <system_error>
#include <utility>

using namespace DirectX;

namespace GameLogicTests
{

namespace
{

using Clock = std::chrono::steady_clock;

constexpr double MILLISECONDS_PER_TICK = 1000.0 / static_cast<double>(Game::TICKS_PER_SECOND);

// A snapshot is taken by its client, and named in its input, this many ticks after the server wrote it:
// a round trip of 100 milliseconds, as in the figures of ADR-059.
constexpr std::uint32_t ROUND_TRIP_TICKS = 3;
// How far behind the newest snapshot a client draws the others: `VIEW_DELAY_TICKS` of `GameClient`.
constexpr std::uint32_t VIEW_DELAY_TICKS = 2;

// The server leads each player's ways this often: `WAYS_EVERY_TICKS` of `OrderDirector.cpp`.
constexpr std::uint32_t WAYS_EVERY_TICKS = 10;
// The ways that are timed beside the server are led in this many fields in turn. The server keeps one for each
// player, each of several megabytes: a single field would lie in the cache and seem cheaper than the server's do.
constexpr std::size_t PROBE_FIELDS = 24;

// How long the players get to take their orders and walk to their places, after which the run has failed.
constexpr std::uint32_t MOST_SET_UP_TICKS = 12000;
// After this long every site takes any garrison, so that the last few players are not turned away forever.
constexpr std::uint32_t STRICT_SHARE_TICKS = 2000;
// Once everybody is in place the fight runs this long before it is timed.
constexpr std::uint32_t SETTLE_TICKS = 90;
// The encoders that are timed beside the server's start from nothing, and are not counted until they have caught up.
constexpr std::uint32_t SHADOW_WARM_UP_TICKS = 60;

// Where not everybody can take the same order this many players at a time look for one, so that those who shoot at each
// other for another board are not in the way of the rest.
constexpr std::size_t MOST_CALLED = 40;

constexpr float ARRIVED_METERS = 30.0f;
constexpr float POST_SPACING_METERS = 1.5f;
constexpr float NODE_SPACING_METERS = 90.0f;
constexpr float ROUTE_STEP_METERS = 2.0f;

[[nodiscard]] double MillisecondsOf(std::chrono::nanoseconds _duration) noexcept
{
  return std::chrono::duration<double, std::milli>(_duration).count();
}

[[nodiscard]] double MillisecondsSince(Clock::time_point _start) noexcept
{
  return MillisecondsOf(Clock::now() - _start);
}

[[nodiscard]] float MetersBetween(const XMFLOAT2& _a, const XMFLOAT2& _b) noexcept
{
  return std::hypot(_a.x - _b.x, _a.y - _b.y);
}

[[nodiscard]] XMFLOAT2 OnTheMap(const XMFLOAT3& _place) noexcept
{
  return {_place.x, _place.z};
}

[[nodiscard]] float BearingOf(const XMFLOAT2& _from, const XMFLOAT2& _to) noexcept
{
  return std::atan2(_to.x - _from.x, _to.y - _from.y);
}

// The seeds of a sunflower, as the server stands players around the start.
[[nodiscard]] XMFLOAT2 AroundAt(const XMFLOAT2& _middle, std::size_t _index) noexcept
{
  constexpr float TURN_RADIANS = 2.39996323f;
  const float outMeters = POST_SPACING_METERS * std::sqrt(static_cast<float>(_index));
  const float turnRadians = TURN_RADIANS * static_cast<float>(_index);
  return {_middle.x + outMeters * std::sin(turnRadians), _middle.y + outMeters * std::cos(turnRadians)};
}

[[nodiscard]] std::uint32_t GarrisonSize(const Game::OrderOffer& _offer, const Game::Arena& _arena) noexcept
{
  if (_offer.kind != Game::OrderKind::Clear || _offer.site >= _arena.Sites().size())
  {
    return 0;
  }
  const bool isNest = _arena.Sites()[_offer.site].kit == Game::SiteKitKind::Nest;
  const Game::GarrisonDesc garrison = isNest ? Game::NestGarrisonOf(_offer.strength) : Game::GarrisonOf(_offer.strength);
  return garrison.riflemen + garrison.runners;
}

// The deployed landscape, found from the working directory as the game finds it from its own.
[[nodiscard]] std::filesystem::path LandscapeDirectory()
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(std::filesystem::current_path(), ignored);
  while (!at.empty())
  {
    std::filesystem::path found = Game::FindLandscapeDirectory(at / "VectorDawn");
    const std::filesystem::path above = at.parent_path();
    if (!found.empty() || above == at)
    {
      return found;
    }
    at = above;
  }
  return {};
}

// The ways from the hub to each site, as points a few steps apart. The game's own ways reach 150 m, so a way
// goes over the points of a coarse grid, from each to the next as `WayField` leads.
class Routes
{
public:
  Routes(const Game::Arena& _arena, const std::vector<std::size_t>& _sites)
    : m_ways(_arena)
  {
    const Game::Heightfield& ground = _arena.Ground();
    m_places.push_back({_arena.Start().xMeters, _arena.Start().zMeters});
    // Some sites have a building in the middle: then the way ends beside it.
    constexpr float BESIDE_METERS = 9.0f;
    constexpr std::array<XMFLOAT2, ENDS> BESIDE{
      {{0.0f, 0.0f}, {BESIDE_METERS, 0.0f}, {-BESIDE_METERS, 0.0f}, {0.0f, BESIDE_METERS}, {0.0f, -BESIDE_METERS}}};
    for (const std::size_t site : _sites)
    {
      for (const XMFLOAT2& beside : BESIDE)
      {
        m_places.push_back({_arena.Sites()[site].xMeters + beside.x, _arena.Sites()[site].zMeters + beside.y});
      }
    }
    const auto columns = static_cast<std::size_t>((ground.MaxXMeters() - ground.MinXMeters()) / NODE_SPACING_METERS);
    const auto rows = static_cast<std::size_t>((ground.MaxZMeters() - ground.MinZMeters()) / NODE_SPACING_METERS);
    for (std::size_t row = 1; row < rows; ++row)
    {
      for (std::size_t column = 1; column < columns; ++column)
      {
        m_places.push_back({ground.MinXMeters() + static_cast<float>(column) * NODE_SPACING_METERS,
                            ground.MinZMeters() + static_cast<float>(row) * NODE_SPACING_METERS});
      }
    }
    // The game's ways are over a grid, and here and there a facet between its corners is too steep to climb. A leg
    // that a player does not get along is taken out, and the ways are looked for again without it.
    constexpr int MOST_TRIES = 40;
    Spread();
    for (int attempt = 0; attempt < MOST_TRIES && !AreWalked(_arena, _sites.size()); ++attempt)
    {
      Spread();
    }
  }

  // The points to walk by to a site, in the order the sites were given. Empty when none was found.
  [[nodiscard]] const std::vector<XMFLOAT2>& To(std::size_t _site) const noexcept
  {
    return m_routes[_site];
  }

private:
  // Trace the way to every site and walk it as a player does. False when a leg had to be taken out.
  [[nodiscard]] bool AreWalked(const Game::Arena& _arena, std::size_t _sites)
  {
    m_routes.clear();
    bool isEachWalked = true;
    for (std::size_t site = 0; site < _sites; ++site)
    {
      std::size_t end = 1 + site * ENDS;
      while (m_before[end] == NOWHERE && end < (site + 1) * ENDS)
      {
        ++end;
      }
      std::vector<std::size_t> ends;
      m_routes.push_back(Trace(end, ends));
      isEachWalked = IsWalked(_arena, m_routes.back(), ends) && isEachWalked;
    }
    return isEachWalked;
  }

  // `_ends` has, for each point, the place its leg goes to.
  [[nodiscard]] bool IsWalked(const Game::Arena& _arena, const std::vector<XMFLOAT2>& _route, const std::vector<std::size_t>& _ends)
  {
    constexpr int MOST_TICKS_TO_A_POINT = 45;
    if (_route.empty())
    {
      return true;
    }
    Game::MotionState walker;
    walker.feet = {_route.front().x, _arena.GroundMeters(_route.front().x, _route.front().y), _route.front().y};
    walker.grounded = true;
    for (std::size_t point = 1; point < _route.size(); ++point)
    {
      int ticks = 0;
      while (MetersBetween(OnTheMap(walker.feet), _route[point]) >= ROUTE_STEP_METERS && ++ticks <= MOST_TICKS_TO_A_POINT)
      {
        const Game::MoveInput input{
          .forward = 1.0f, .yawRadians = BearingOf(OnTheMap(walker.feet), _route[point]), .buttons = Game::Button::SPRINT};
        Game::StepMotion(walker, Game::Quantized(input), _arena);
      }
      if (ticks > MOST_TICKS_TO_A_POINT)
      {
        m_closed.emplace_back(m_before[_ends[point]], _ends[point]);
        return false;
      }
    }
    return true;
  }

  static constexpr std::size_t NOWHERE = static_cast<std::size_t>(-1);
  static constexpr std::size_t ENDS = 5; // places tried for the end of the way to a site

  [[nodiscard]] static XMVECTOR XM_CALLCONV FeetAt(const XMFLOAT2& _place) noexcept
  {
    return XMVectorSet(_place.x, 0.0f, _place.y, 0.0f);
  }

  // From the hub outward: the nearest place not yet done is done next, and reaches those around it.
  void Spread()
  {
    m_meters.assign(m_places.size(), Game::WayField::NO_WAY);
    m_before.assign(m_places.size(), NOWHERE);
    std::vector<bool> isDone(m_places.size(), false);
    m_meters[0] = 0.0f;
    for (std::size_t round = 0; round < m_places.size(); ++round)
    {
      std::size_t nearest = NOWHERE;
      for (std::size_t place = 0; place < m_places.size(); ++place)
      {
        if (!isDone[place] && m_meters[place] != Game::WayField::NO_WAY && (nearest == NOWHERE || m_meters[place] < m_meters[nearest]))
        {
          nearest = place;
        }
      }
      if (nearest == NOWHERE)
      {
        break;
      }
      isDone[nearest] = true;
      m_ways.LeadTo(FeetAt(m_places[nearest]));
      for (std::size_t place = 0; place < m_places.size(); ++place)
      {
        if (isDone[place] || std::ranges::find(m_closed, std::pair(nearest, place)) != m_closed.end() ||
            MetersBetween(m_places[place], m_places[nearest]) > Game::WayField::REACH_METERS)
        {
          continue;
        }
        const float meters = m_meters[nearest] + m_ways.MetersFrom(FeetAt(m_places[place]));
        if (meters < m_meters[place])
        {
          m_meters[place] = meters;
          m_before[place] = nearest;
        }
      }
    }
  }

  [[nodiscard]] std::vector<XMFLOAT2> Trace(std::size_t _place, std::vector<std::size_t>& _outEnds)
  {
    if (m_before[_place] == NOWHERE)
    {
      return {};
    }
    std::vector<std::size_t> legs;
    for (std::size_t place = _place; place != NOWHERE; place = m_before[place])
    {
      legs.push_back(place);
    }
    std::ranges::reverse(legs);
    std::vector<XMFLOAT2> route{m_places[legs.front()]};
    _outEnds.assign(1, legs.front());
    constexpr std::size_t MOST_STEPS = 400;
    for (std::size_t leg = 1; leg < legs.size(); ++leg)
    {
      const XMFLOAT2& to = m_places[legs[leg]];
      m_ways.LeadTo(FeetAt(to));
      XMFLOAT2 at = route.back();
      for (std::size_t step = 0; step < MOST_STEPS && MetersBetween(at, to) > ROUTE_STEP_METERS; ++step)
      {
        const XMVECTOR way = m_ways.Toward(FeetAt(at));
        if (XMVectorGetX(XMVector3LengthSq(way)) < 0.25f)
        {
          break;
        }
        at = {at.x + XMVectorGetX(way) * ROUTE_STEP_METERS, at.y + XMVectorGetZ(way) * ROUTE_STEP_METERS};
        route.push_back(at);
        _outEnds.push_back(legs[leg]);
      }
    }
    return route;
  }

  Game::WayField m_ways;
  std::vector<XMFLOAT2> m_places; // the hub, the sites, and the coarse grid
  std::vector<float> m_meters;
  std::vector<std::size_t> m_before;
  std::vector<std::pair<std::size_t, std::size_t>> m_closed; // legs that are not walked, from and to
  std::vector<std::vector<XMFLOAT2>> m_routes;
};

// One simulated client. What it sends and what it makes of what it is sent is what `GameClient` does: it takes the
// snapshots with a decoder of its own, and every input names the newest one it holds and repeats the ticks before.
struct Bot
{
  std::unique_ptr<Neuron::LoopbackTransport> link;
  Game::SnapshotDecoder decoder;
  Game::SnapshotMessage snapshot;
  std::deque<std::pair<std::uint32_t, Neuron::Message>> onTheWay; // with the tick each was sent in
  std::deque<Game::InputFrame> recent;                            // the newest first
  std::uint32_t clientTick = 0;
  std::uint32_t newestHeld = 0; // the newest snapshot it holds

  // Whom it is steered by, which a client does not know: `Pilots` reads the server for it.
  Game::Random random{1};
  std::size_t home = 0;   // which of the held sites its place is at
  XMFLOAT2 post{};        // its place there
  float standsOut = 0.0f; // where it stands before the terminal, each from 0 to 1
  float standsAside = 0.0f;
  std::size_t routePoint = 0;
  bool isCalled = false;   // to the terminal, to take one
  bool keepsOrder = false; // the order it has out is one it fights
  bool hasArrived = false;
  XMFLOAT2 feetBefore{};
  std::uint32_t blockedTicks = 0;
  std::uint32_t detourTicks = 0;
  float detourRadians = 0.0f;
  float circleRadians = 0.0f;

  std::size_t snapshotBytes = 0; // in the last step
  std::size_t eventBytes = 0;
  std::size_t boardBytes = 0;
};

// The parts of a step that are public can be run beside the server on the state it left.
struct Shadow
{
  Game::Interest interest;
  Game::SnapshotEncoder encoder;
  Game::SnapshotMessage snapshot;
};

// Where somebody stood on the map at the end of a tick.
struct Standing
{
  Game::SoldierId id = 0;
  XMFLOAT2 at{};
};

class Crowd
{
public:
  Crowd(const CrowdScenario& _scenario, Game::Arena _arena)
    : m_scenario(_scenario),
      m_server(std::move(_arena), TuningOf(_scenario)),
      m_bots(_scenario.players)
  {
    PickSites();
  }

  void Run(CrowdResult& _outResult)
  {
    m_result = &_outResult;
    Join();
    SetUp();
    if (!_outResult.problem.empty())
    {
      return;
    }
    Describe();
    Time();
    Split();
  }

private:
  // The orders of a scenario. The garrisons think, walk, shoot and are told of as in the game. They are woken from
  // further off, their shots go wide and the runners do not strike, so that the same crowd stands from the first
  // timed tick to the last: with the game's own numbers a fight this size is over within a minute.
  [[nodiscard]] static Game::OrderTuning TuningOf(const CrowdScenario& _scenario)
  {
    Game::OrderTuning tuning;
    const float wakeMeters = _scenario.place == CrowdPlace::Hub ? 3000.0f : 60.0f;
    tuning.wakeMeters = wakeMeters;
    tuning.runnerWakeMeters = wakeMeters;
    tuning.packWakeMeters = wakeMeters;
    tuning.playerRespawnTicks = 1;
    tuning.soldier.aimErrorRadians = 6.0f;
    tuning.soldier.strength = 100.0f;
    tuning.runner.strength = 100.0f;
    tuning.runner.strikeFromMeters = 0.0f;
    tuning.seed = _scenario.seed;
    return tuning;
  }

  [[nodiscard]] const Game::Arena& World() const noexcept
  {
    return m_server.Fight().World();
  }
  [[nodiscard]] const Game::Soldier* Body(std::size_t _bot) const noexcept
  {
    return Body(m_server.Player(_bot));
  }
  // `Simulation::Find` looks through everybody. The benchmark asks for so many that it keeps an index.
  [[nodiscard]] const Game::Soldier* Body(Game::SoldierId _id) const noexcept
  {
    const std::vector<Game::Soldier>& bodies = m_server.Fight().Soldiers();
    const std::size_t index = m_indexOf[_id];
    return index < bodies.size() && bodies[index].id == _id ? &bodies[index] : nullptr;
  }
  void IndexBodies()
  {
    const std::vector<Game::Soldier>& bodies = m_server.Fight().Soldiers();
    for (std::size_t index = 0; index < bodies.size(); ++index)
    {
      m_indexOf[bodies[index].id] = index;
    }
    std::vector<Standing>& now = m_stood[m_server.Fight().Tick() % m_stood.size()];
    now.clear();
    for (const Game::Soldier& body : bodies)
    {
      if (body.kind == Game::BodyKind::Soldier && Game::IsAlive(body.vitals))
      {
        now.push_back({.id = body.id, .at = OnTheMap(body.motion.feet)});
      }
    }
  }

  // Whether a shot nearly straight up goes past everybody. The server tests it against where they stood when the
  // client drew them, so that is what is looked at. A runner is lower than the weapon and never in the way.
  [[nodiscard]] bool IsClearOverhead(std::size_t _bot, const XMFLOAT2& _feet) const
  {
    constexpr float CLEAR_METERS = 0.8f;
    const Game::SoldierId own = m_server.Player(_bot);
    return std::ranges::none_of(m_stood[ViewTickOf(m_bots[_bot]) % m_stood.size()], [own, &_feet](const Standing& _other)
                                { return _other.id != own && MetersBetween(_other.at, _feet) < CLEAR_METERS; });
  }

  [[nodiscard]] static std::uint32_t ViewTickOf(const Bot& _bot) noexcept
  {
    return _bot.newestHeld > VIEW_DELAY_TICKS ? _bot.newestHeld - VIEW_DELAY_TICKS : 0U;
  }

  void PickSites()
  {
    // Every player's board is made from the same seed, so all of them can take one order for one site.
    const Game::OrderDirector board(1, World(), TuningOf(m_scenario));
    for (const Game::OrderOffer& offer : board.Board().offers)
    {
      if (m_scenario.place != CrowdPlace::Spread && m_sites.empty() && GarrisonSize(offer, World()) != 0)
      {
        m_sites.push_back(offer.site);
      }
    }
    for (std::size_t site = 0; m_scenario.place == CrowdPlace::Spread && site < World().Sites().size(); ++site)
    {
      if (!Game::IsOnIsland(World().Sites()[site].kit))
      {
        m_sites.push_back(site);
      }
    }
    std::vector<std::size_t> atSite(m_sites.size(), 0);
    for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
    {
      m_bots[bot].random = Game::Random(m_scenario.seed * 1000U + bot);
      m_bots[bot].standsOut = m_bots[bot].random.Unit();
      m_bots[bot].standsAside = m_bots[bot].random.Unit();
      m_bots[bot].circleRadians = m_bots[bot].random.Unit() * XM_2PI;
      SendHome(bot, bot % m_sites.size(), atSite[bot % m_sites.size()]++);
    }
    if (m_scenario.place != CrowdPlace::Hub)
    {
      m_routes.emplace(World(), m_sites);
    }
  }

  void SendHome(std::size_t _bot, std::size_t _home, std::size_t _place)
  {
    const Game::Arena::SiteDesc& site = World().Sites()[m_sites[_home]];
    const Game::Arena::HubDesc& hub = World().Hub();
    const bool isHub = m_scenario.place == CrowdPlace::Hub;
    m_bots[_bot].home = _home;
    m_bots[_bot].post = AroundAt(isHub ? XMFLOAT2{hub.xMeters, hub.zMeters} : XMFLOAT2{site.xMeters, site.zMeters}, _place);
    m_bots[_bot].routePoint = 0;
    m_bots[_bot].hasArrived = false;
  }

  void Join()
  {
    for (Bot& bot : m_bots)
    {
      Neuron::LoopbackTransport::Pair wire = Neuron::LoopbackTransport::MakePair();
      bot.link = std::move(wire.second);
      if (!m_server.Attach(std::move(wire.first)))
      {
        m_result->problem = "the server turned a client away";
        return;
      }
      Game::Encode(Game::HelloMessage{.world = World().Hash()}, m_bytes);
      bot.link->Send(Neuron::Delivery::Reliable, m_bytes);
    }
    m_result->joinStep = StepServer();
    if (m_server.Players() != m_bots.size())
    {
      m_result->problem = "not every client was welcomed";
    }
  }

  // Everything that is timed as a step. The clients are outside of it.
  std::chrono::nanoseconds StepServer()
  {
    const Clock::time_point start = Clock::now();
    m_server.Step();
    const std::chrono::nanoseconds took = Clock::now() - start;
    IndexBodies();
    TakeWhatWasSent();
    return took;
  }

  std::chrono::nanoseconds StepAll()
  {
    CountGarrisons();
    for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
    {
      SendInput(bot);
    }
    return StepServer();
  }

  void TakeWhatWasSent()
  {
    const std::uint32_t tick = m_server.Fight().Tick();
    for (Bot& bot : m_bots)
    {
      bot.snapshotBytes = 0;
      bot.eventBytes = 0;
      bot.boardBytes = 0;
      Neuron::Message message;
      while (bot.link->Receive(message))
      {
        Game::MessageKind kind = Game::MessageKind::Hello;
        (void)Game::PeekKind(message.bytes, kind);
        if (kind == Game::MessageKind::Snapshot)
        {
          bot.snapshotBytes += message.bytes.size();
          m_result->largestDatagram = std::max(m_result->largestDatagram, message.bytes.size());
        }
        else if (kind == Game::MessageKind::Events)
        {
          bot.eventBytes += message.bytes.size();
        }
        else
        {
          bot.boardBytes += message.bytes.size();
        }
        bot.onTheWay.emplace_back(tick, std::move(message));
      }
    }
  }

  // Read what has had time to arrive before the step about to be taken.
  void Read(Bot& _bot)
  {
    const std::uint32_t nextTick = m_server.Fight().Tick() + 1;
    while (!_bot.onTheWay.empty() && _bot.onTheWay.front().first + ROUND_TRIP_TICKS <= nextTick)
    {
      const Neuron::Message message = std::move(_bot.onTheWay.front().second);
      _bot.onTheWay.pop_front();
      Game::MessageKind kind = Game::MessageKind::Hello;
      bool isRead = Game::PeekKind(message.bytes, kind);
      if (isRead && kind == Game::MessageKind::Snapshot)
      {
        isRead = _bot.decoder.Decode(message.bytes, _bot.snapshot);
        _bot.newestHeld = isRead ? std::max(_bot.newestHeld, _bot.snapshot.serverTick) : _bot.newestHeld;
      }
      else if (isRead && kind == Game::MessageKind::Events)
      {
        isRead = Game::Decode(message.bytes, m_eventsRead);
      }
      else if (isRead && kind == Game::MessageKind::Board)
      {
        Game::BoardMessage board;
        isRead = Game::Decode(message.bytes, board);
      }
      m_result->refusedMessages += isRead ? 0U : 1U;
    }
  }

  void SendInput(std::size_t _bot)
  {
    Bot& bot = m_bots[_bot];
    Read(bot);
    Game::InputFrame frame{.weapon = Game::WeaponKind::Autorifle};
    frame.move = Game::Quantized(Steer(_bot));
    frame.viewTick = ViewTickOf(bot);
    bot.recent.push_front(frame);
    if (bot.recent.size() > Game::MAX_INPUT_FRAMES)
    {
      bot.recent.pop_back();
    }
    Game::InputMessage input{.clientTick = ++bot.clientTick, .lastServerTickSeen = bot.newestHeld};
    input.frames.assign(bot.recent.begin(), bot.recent.end());
    Game::Encode(input, m_bytes);
    bot.link->Send(Neuron::Delivery::Datagram, m_bytes);
  }

  // A few more than are asked for: when a player falls all the same, its garrison is dismissed.
  [[nodiscard]] std::size_t WantedGarrison() const noexcept
  {
    return m_scenario.awakeAi + m_scenario.awakeAi / 50;
  }

  // The garrisons the players mean to fight, by the site they stand at.
  void CountGarrisons()
  {
    m_garrisonAt.assign(m_sites.size(), 0);
    m_garrison = 0;
    for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
    {
      const Game::OrderDirector* orders = m_server.Orders(bot);
      if (orders == nullptr || orders->Board().stage != Game::OrderStage::Out)
      {
        m_bots[bot].keepsOrder = false;
      }
      else if (m_bots[bot].keepsOrder)
      {
        const std::uint32_t size = GarrisonSize(orders->Board().active, World());
        m_garrisonAt[m_bots[bot].home] += size;
        m_garrison += size;
      }
    }
    // The next in line are called when those before them have an order they keep.
    std::size_t called = 0;
    for (Bot& bot : m_bots)
    {
      bot.isCalled = bot.isCalled && !bot.keepsOrder;
      called += bot.isCalled ? 1U : 0U;
    }
    for (Bot& bot : m_bots)
    {
      if (!bot.isCalled && !bot.keepsOrder && (called < MOST_CALLED || m_sites.size() == 1))
      {
        bot.isCalled = true;
        ++called;
      }
    }
  }

  // What a player does in one tick. It goes to the terminal until enough of the garrison is out, takes an order there,
  // walks to its place and then runs in circles around it. In the spread scenario a player whose board has no offer
  // for a site that is short of a garrison takes one all the same and is shot by the others for it: that fails the
  // order, and the next board has other offers. Nothing but inputs and requests reaches the server.
  [[nodiscard]] Game::MoveInput Steer(std::size_t _bot)
  {
    Bot& bot = m_bots[_bot];
    const Game::Soldier* body = Body(_bot);
    const Game::OrderDirector* orders = m_server.Orders(_bot);
    if (body == nullptr || orders == nullptr || !Game::IsAlive(body->vitals))
    {
      // Whoever has fallen starts from the hub again.
      bot.routePoint = 0;
      bot.hasArrived = false;
      return {};
    }
    const XMFLOAT2 feet = OnTheMap(body->motion.feet);
    const Game::Arena::HubDesc& hub = World().Hub();
    const bool isAtTheHub = MetersBetween(feet, {hub.xMeters, hub.zMeters}) < 45.0f;
    const bool wantsMore = m_garrison < WantedGarrison();
    if (orders->Board().active.kind == Game::OrderKind::Shutdown && orders->Board().stage != Game::OrderStage::None)
    {
      // The server stood this one up in the hub's gate, or it ran through: it goes straight back.
      const std::optional<Game::Arena::GateDesc>& gate = World().Sites()[orders->Board().active.site].gate;
      return gate.has_value() ? Toward(bot, feet, {gate->xMeters, gate->zMeters}) : Game::MoveInput{};
    }
    const bool isRejected = wantsMore && orders->Board().stage == Game::OrderStage::Out && !bot.keepsOrder;
    if (isRejected)
    {
      return AtRival(_bot, feet);
    }
    if (orders->Board().stage == Game::OrderStage::None && wantsMore && isAtTheHub)
    {
      if (!bot.isCalled)
      {
        return {};
      }
      const XMFLOAT2 terminal{hub.terminalXMeters, hub.terminalZMeters};
      // Each stands on a spot of its own before it: two in one place cannot shoot at each other.
      const float outRadians = BearingOf(terminal, {hub.xMeters, hub.zMeters});
      const float outMeters = 1.0f + bot.standsOut * 1.2f;
      const float asideMeters = (bot.standsAside - 0.5f) * 3.0f;
      const XMFLOAT2 spot{terminal.x + std::sin(outRadians) * outMeters + std::cos(outRadians) * asideMeters,
                          terminal.y + std::cos(outRadians) * outMeters - std::sin(outRadians) * asideMeters};
      if (MetersBetween(feet, spot) > 0.3f && !(bot.blockedTicks > 3 && MetersBetween(feet, terminal) < Game::TERMINAL_REACH_METERS))
      {
        return Toward(bot, feet, spot);
      }
      AskForOrder(_bot, orders->Board());
      return AtRival(_bot, feet);
    }
    if (m_routes.has_value() && !bot.hasArrived)
    {
      const std::vector<XMFLOAT2>& route = m_routes->To(bot.home);
      while (bot.routePoint < route.size() && MetersBetween(feet, route[bot.routePoint]) < ROUTE_STEP_METERS)
      {
        ++bot.routePoint;
      }
      if (bot.routePoint < route.size())
      {
        return Toward(bot, feet, route[bot.routePoint]);
      }
      bot.hasArrived = true;
    }
    return Circle(_bot, feet);
  }

  void AskForOrder(std::size_t _bot, const Game::OrderBoard& _board)
  {
    Bot& bot = m_bots[_bot];
    // The board it reads is the server's. Whatever was asked for in the last step has been answered by now.
    std::optional<std::uint8_t> chosen;
    std::uint32_t fewest = 0;
    const std::size_t share = m_scenario.awakeAi * 3 / (m_sites.size() * 2) + 1;
    for (std::uint8_t offer = 0; offer < _board.offerCount; ++offer)
    {
      const std::uint32_t size = GarrisonSize(_board.offers[offer], World());
      const auto home = std::ranges::find(m_sites, _board.offers[offer].site);
      if (size == 0 || home == m_sites.end())
      {
        continue;
      }
      const std::uint32_t there = m_garrisonAt[static_cast<std::size_t>(home - m_sites.begin())];
      const bool hasRoom = m_sites.size() == 1 || m_server.Fight().Tick() > STRICT_SHARE_TICKS || there + size <= share;
      if (hasRoom && (!chosen.has_value() || there < fewest))
      {
        chosen = offer;
        fewest = there;
      }
    }
    if (chosen.has_value())
    {
      const std::uint32_t size = GarrisonSize(_board.offers[*chosen], World());
      const auto home = static_cast<std::size_t>(std::ranges::find(m_sites, _board.offers[*chosen].site) - m_sites.begin());
      SendHome(_bot, home, m_garrisonAt[home]);
      m_garrisonAt[home] += size;
      m_garrison += size;
      bot.keepsOrder = true;
    }
    else
    {
      // Another site comes on the board in the place of the one that is taken. Of those that stand up few bodies any will do:
      // the bodies stay in the fight, lying at the site, for as long as the player does.
      constexpr std::uint32_t FEW_BODIES = 4;
      chosen = std::uint8_t{0};
      std::uint32_t seen = 0;
      for (std::uint8_t offer = 0; offer < _board.offerCount; ++offer)
      {
        const std::uint32_t size = GarrisonSize(_board.offers[offer], World());
        const bool isFewer = size < GarrisonSize(_board.offers[*chosen], World());
        if (size <= FEW_BODIES ? bot.random.Next() % ++seen == 0 : seen == 0 && isFewer)
        {
          chosen = offer;
        }
      }
    }
    Game::Encode(Game::TakeOrderMessage{.offer = *chosen, .seen = _board.offers[*chosen]}, m_bytes);
    bot.link->Send(Neuron::Delivery::Reliable, m_bytes);
  }

  // Stand and shoot at the nearest player who wants to be rid of an order, if there is one.
  [[nodiscard]] Game::MoveInput AtRival(std::size_t _bot, const XMFLOAT2& _feet) const
  {
    constexpr float FARTHEST_METERS = 50.0f;
    float nearestMeters = FARTHEST_METERS;
    Game::MoveInput input;
    for (std::size_t other = 0; other < m_bots.size(); ++other)
    {
      const Game::OrderDirector* orders = m_server.Orders(other);
      const Game::Soldier* body = Body(other);
      if (other == _bot || body == nullptr || !Game::IsAlive(body->vitals) || m_bots[other].keepsOrder || orders == nullptr ||
          orders->Board().stage != Game::OrderStage::Out)
      {
        continue;
      }
      const XMFLOAT2 at = OnTheMap(body->motion.feet);
      const float meters = MetersBetween(_feet, at);
      if (meters > 0.05f && meters < nearestMeters)
      {
        nearestMeters = meters;
        input = {.yawRadians = BearingOf(_feet, at), .buttons = Game::Button::FIRE};
      }
    }
    return input;
  }

  // Run at a place, and around whatever is in the way: a player who has stood still for a while goes to one side.
  [[nodiscard]] static Game::MoveInput Toward(Bot& _bot, const XMFLOAT2& _feet, const XMFLOAT2& _to)
  {
    constexpr float STANDS_METERS = 0.04f;
    constexpr std::uint32_t BLOCKED_TICKS = 10;
    constexpr std::uint32_t DETOUR_TICKS = 25;
    _bot.blockedTicks = MetersBetween(_feet, _bot.feetBefore) < STANDS_METERS ? _bot.blockedTicks + 1 : 0;
    _bot.feetBefore = _feet;
    if (_bot.blockedTicks > BLOCKED_TICKS)
    {
      _bot.blockedTicks = 0;
      _bot.detourTicks = DETOUR_TICKS;
      _bot.detourRadians = std::copysign(1.0f + _bot.random.Unit(), _bot.random.Signed());
    }
    float yawRadians = BearingOf(_feet, _to);
    if (_bot.detourTicks > 0)
    {
      --_bot.detourTicks;
      yawRadians += _bot.detourRadians;
    }
    return {.forward = 1.0f, .yawRadians = yawRadians, .buttons = Game::Button::SPRINT};
  }

  // Circles of a few meters around its place, with the weapon held over the heads of the others.
  [[nodiscard]] Game::MoveInput Circle(std::size_t _bot, const XMFLOAT2& _feet)
  {
    Bot& bot = m_bots[_bot];
    constexpr float LEASH_METERS = 10.0f;
    constexpr float TURN_RADIANS_PER_TICK = 0.05f;
    constexpr float RAISED_RADIANS = 1.2f;
    const std::uint32_t cycleTicks = m_scenario.burstTicks + m_scenario.restTicks;
    bot.circleRadians += TURN_RADIANS_PER_TICK;
    Game::MoveInput input{.forward = 1.0f, .yawRadians = bot.circleRadians, .pitchRadians = RAISED_RADIANS};
    if (MetersBetween(_feet, bot.post) > LEASH_METERS)
    {
      input.yawRadians = Toward(bot, _feet, bot.post).yawRadians;
    }
    // Not all at once: each player's bursts begin elsewhere in the cycle.
    if ((bot.clientTick + static_cast<std::uint32_t>(bot.post.x * 7.0f + 4000.0f)) % cycleTicks < m_scenario.burstTicks &&
        IsClearOverhead(_bot, _feet))
    {
      input.buttons = Game::Button::FIRE;
    }
    return input;
  }

  [[nodiscard]] bool IsInPlace(std::size_t _bot) const
  {
    const Game::Soldier* body = Body(_bot);
    return body != nullptr && Game::IsAlive(body->vitals) && (m_scenario.place == CrowdPlace::Hub || m_bots[_bot].hasArrived) &&
           MetersBetween(OnTheMap(body->motion.feet), m_bots[_bot].post) <= ARRIVED_METERS;
  }

  [[nodiscard]] std::uint32_t AwakeAi() const
  {
    std::uint32_t awake = 0;
    for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
    {
      const Game::OrderDirector* orders = m_server.Orders(bot);
      if (orders == nullptr)
      {
        continue;
      }
      for (const Game::SoldierId id : orders->Garrison())
      {
        const Game::Soldier* body = Body(id);
        awake += body != nullptr && Game::IsAlive(body->vitals) && orders->IsAwake(id) ? 1U : 0U;
      }
    }
    return awake;
  }

  void SetUp()
  {
    std::uint32_t readyTicks = 0;
    std::size_t inPlace = 0;
    std::uint32_t awake = 0;
    while (m_result->problem.empty() && readyTicks < SETTLE_TICKS)
    {
      if (++m_result->setUpTicks > MOST_SET_UP_TICKS)
      {
        m_result->problem = "after " + std::to_string(MOST_SET_UP_TICKS) + " ticks " + std::to_string(inPlace) + " of " +
                            std::to_string(m_bots.size()) + " players were in place and " + std::to_string(awake) + " of " +
                            std::to_string(m_scenario.awakeAi) + " were awake";
        return;
      }
      StepAll();
      inPlace = 0;
      for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
      {
        inPlace += IsInPlace(bot) ? 1U : 0U;
      }
      // One who fell on the way has minutes to walk again, and the crowd does not wait for the last few.
      const bool isReady = inPlace * 100 >= m_bots.size() * 95;
      awake = isReady ? AwakeAi() : awake;
      readyTicks = isReady && awake >= m_scenario.awakeAi ? readyTicks + 1 : 0;
    }
  }

  void Describe()
  {
    std::vector<bool> isHeld(m_sites.size(), false);
    for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
    {
      isHeld[m_bots[bot].home] = true;
      m_result->parties += m_bots[bot].keepsOrder ? 1U : 0U;
      m_result->partiesWithWays += AwakeRiflemen(bot).empty() ? 0U : 1U;
    }
    m_result->mostAtASite = std::ranges::max(m_garrisonAt);
    m_result->sitesHeld = static_cast<std::size_t>(std::ranges::count(isHeld, true));
  }

  void Time()
  {
    const auto deaths = [this]
    {
      std::uint32_t all = 0;
      for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
      {
        const Game::OrderDirector* orders = m_server.Orders(bot);
        all += orders != nullptr ? orders->PlayerDeaths() : 0U;
      }
      return all;
    };
    const std::uint32_t deathsBefore = deaths();
    m_result->clients.assign(m_bots.size(), {});
    m_result->ticks.reserve(m_scenario.timedTicks);
    std::vector<std::uint64_t> second(m_bots.size(), 0);
    for (std::uint32_t timed = 0; timed < m_scenario.timedTicks; ++timed)
    {
      CrowdTick tick{.step = StepAll()};
      tick.tick = m_server.Fight().Tick();
      tick.awakeAi = AwakeAi();
      tick.bodies = static_cast<std::uint32_t>(m_server.Fight().Soldiers().size());
      tick.events = static_cast<std::uint32_t>(m_server.Fight().Events().size());
      for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
      {
        const Bot& from = m_bots[bot];
        CrowdClient& client = m_result->clients[bot];
        const Game::Soldier* body = Body(bot);
        const std::size_t bytes = from.snapshotBytes + from.eventBytes + from.boardBytes;
        client.snapshotBytes += from.snapshotBytes;
        client.eventBytes += from.eventBytes;
        client.boardBytes += from.boardBytes;
        tick.sentBytes += bytes;
        tick.playersAlive += body != nullptr && Game::IsAlive(body->vitals) ? 1U : 0U;
        second[bot] += bytes;
        if ((timed + 1) % Game::TICKS_PER_SECOND == 0)
        {
          client.worstSecondBytes = std::max(client.worstSecondBytes, second[bot]);
          second[bot] = 0;
        }
        m_result->acknowledged += from.newestHeld + ROUND_TRIP_TICKS == tick.tick ? 1U : 0U;
        m_result->mostTold = std::max(m_result->mostTold, m_server.ToldOf(bot).size());
      }
      m_result->ticks.push_back(tick);
    }
    m_result->playerDeaths = deaths() - deathsBefore;
  }

  // The riflemen of a player's order that are awake and stand.
  [[nodiscard]] std::vector<const Game::Soldier*> AwakeRiflemen(std::size_t _bot) const
  {
    std::vector<const Game::Soldier*> riflemen;
    const Game::OrderDirector* orders = m_server.Orders(_bot);
    if (orders != nullptr)
    {
      for (const Game::SoldierId id : orders->Garrison())
      {
        const Game::Soldier* body = Body(id);
        if (body != nullptr && body->kind == Game::BodyKind::Soldier && Game::IsAlive(body->vitals) && orders->IsAwake(id))
        {
          riflemen.push_back(body);
        }
      }
    }
    return riflemen;
  }

  void Split()
  {
    std::vector<Shadow> shadows(m_bots.size());
    std::vector<Game::WayField> fields;
    if (m_result->partiesWithWays > 0)
    {
      const Game::WayField made(World());
      fields.assign(std::min(PROBE_FIELDS, m_result->partiesWithWays), made);
    }
    std::optional<Game::Simulation> copy;
    const std::uint32_t warmUpTicks = std::min(SHADOW_WARM_UP_TICKS, m_scenario.splitTicks / 2);
    for (std::uint32_t tick = 0; tick < m_scenario.splitTicks; ++tick)
    {
      const std::chrono::nanoseconds step = StepAll();
      const bool isCounted = tick >= warmUpTicks;
      if (isCounted)
      {
        m_result->split.stepMilliseconds.push_back(MillisecondsOf(step));
        SplitWays(tick, fields);
      }
      SplitInterest(shadows, isCounted);
      SplitSnapshots(shadows, isCounted);
      if (isCounted)
      {
        SplitEvents(shadows);
      }
      if (isCounted && tick % WAYS_EVERY_TICKS == 0)
      {
        // The commands of the last step are still given, so the copy takes the step after it as the server is about to.
        copy = m_server.Fight();
        const Clock::time_point start = Clock::now();
        copy->Step();
        m_result->split.simulationMilliseconds.push_back(MillisecondsSince(start));
      }
    }
  }

  void SplitWays(std::uint32_t _tick, std::vector<Game::WayField>& _fields)
  {
    // The server leads the ways of each party every ten ticks, counted from when its garrison woke. Which are due in one
    // tick is not told, so they are dealt out evenly here: the mean is the server's and the spread between ticks is not.
    double leadMilliseconds = 0.0;
    double askMilliseconds = 0.0;
    std::size_t party = 0;
    for (std::size_t bot = 0; bot < m_bots.size(); ++bot)
    {
      const std::vector<const Game::Soldier*> riflemen = AwakeRiflemen(bot);
      const Game::Soldier* player = Body(bot);
      if (riflemen.empty() || player == nullptr || !Game::IsAlive(player->vitals) || party++ % WAYS_EVERY_TICKS != _tick % WAYS_EVERY_TICKS)
      {
        continue;
      }
      Game::WayField& ways = _fields[m_result->split.leads % _fields.size()];
      ++m_result->split.leads;
      Clock::time_point start = Clock::now();
      ways.LeadTo(XMLoadFloat3(&player->motion.feet));
      leadMilliseconds += MillisecondsSince(start);
      start = Clock::now();
      XMVECTOR sum = XMVectorZero();
      for (const Game::Soldier* rifleman : riflemen)
      {
        sum = XMVectorAdd(sum, ways.Toward(XMLoadFloat3(&rifleman->motion.feet)));
      }
      // Every rifleman may ask in every tick, and the ways of this party are only at hand in one of ten.
      askMilliseconds += MillisecondsSince(start) * static_cast<double>(WAYS_EVERY_TICKS);
      m_sink += XMVectorGetX(sum);
    }
    m_result->split.leadMilliseconds.push_back(leadMilliseconds);
    m_result->split.askMilliseconds.push_back(askMilliseconds);
  }

  void SplitInterest(std::vector<Shadow>& _shadows, bool _isCounted)
  {
    const std::vector<Game::Soldier>& bodies = m_server.Fight().Soldiers();
    const Clock::time_point start = Clock::now();
    m_grid.Clear();
    for (std::size_t index = 0; index < bodies.size(); ++index)
    {
      m_grid.Add(static_cast<std::uint32_t>(index), bodies[index].motion.feet.x, bodies[index].motion.feet.z);
    }
    m_grid.Close();
    for (std::size_t bot = 0; bot < _shadows.size(); ++bot)
    {
      _shadows[bot].interest.Update(m_grid, bodies, Body(bot));
    }
    const double took = MillisecondsSince(start);
    if (!_isCounted)
    {
      return;
    }
    m_result->split.interestMilliseconds.push_back(took);
    for (std::size_t bot = 0; bot < _shadows.size(); ++bot)
    {
      const bool isSame =
        std::ranges::equal(_shadows[bot].interest.Bodies(), m_server.ToldOf(bot), {}, &Game::Interest::Held::id, &Game::Interest::Held::id);
      m_result->split.toldDifferently += isSame ? 0U : 1U;
    }
  }

  // As `GameServer::SendSnapshot` fills and encodes one.
  void SplitSnapshots(std::vector<Shadow>& _shadows, bool _isCounted)
  {
    const std::vector<Game::Soldier>& bodies = m_server.Fight().Soldiers();
    double milliseconds = 0.0;
    for (std::size_t bot = 0; bot < _shadows.size(); ++bot)
    {
      Shadow& shadow = _shadows[bot];
      const Game::OrderDirector* orders = m_server.Orders(bot);
      const Game::Soldier* own = Body(bot);
      if (own == nullptr || orders == nullptr)
      {
        continue;
      }
      const Clock::time_point start = Clock::now();
      Game::SnapshotMessage snapshot;
      snapshot.serverTick = m_server.Fight().Tick();
      snapshot.ownId = own->id;
      snapshot.standing = static_cast<std::uint8_t>(std::min(orders->Standing(), 0xFFU));
      snapshot.playerDeaths = static_cast<std::uint16_t>(std::min(orders->PlayerDeaths(), 0xFFFFU));
      snapshot.ownMotion = own->motion;
      snapshot.ownVitals = own->vitals;
      for (const Game::Interest::Held& held : m_server.ToldOf(bot))
      {
        if (snapshot.others.size() == Game::MAX_SNAPSHOT_BODIES)
        {
          break;
        }
        const Game::Soldier& soldier = bodies[held.index];
        snapshot.others.push_back({.id = soldier.id,
                                   .feet = soldier.motion.feet,
                                   .yawRadians = soldier.command.move.yawRadians,
                                   .pitchRadians = soldier.command.move.pitchRadians,
                                   .shieldPoints = soldier.vitals.shieldPoints,
                                   .platingPoints = soldier.vitals.platingPoints,
                                   .weapon = soldier.command.weapon,
                                   .dashing = soldier.motion.dashTicksLeft > 0,
                                   .kind = soldier.kind,
                                   .windUp = Game::IsAlive(soldier.vitals) ? soldier.command.windUp : 0.0f});
      }
      shadow.encoder.Encode(snapshot, m_bots[bot].newestHeld, m_bytes);
      milliseconds += MillisecondsSince(start);
      if (_isCounted)
      {
        ++m_result->split.snapshots;
        m_result->split.snapshotsOfSameSize += m_bytes.size() == m_bots[bot].snapshotBytes ? 1U : 0U;
      }
    }
    if (_isCounted)
    {
      m_result->split.snapshotMilliseconds.push_back(milliseconds);
    }
  }

  // As `GameServer::SendEvents` chooses and encodes them.
  void SplitEvents(const std::vector<Shadow>& _shadows)
  {
    double milliseconds = 0.0;
    for (std::size_t bot = 0; bot < _shadows.size(); ++bot)
    {
      std::size_t bytes = 0;
      const Clock::time_point start = Clock::now();
      Game::EventsMessage message;
      message.serverTick = m_server.Fight().Tick();
      const auto send = [this, &message, &bytes]
      {
        Game::Encode(message, m_bytes);
        bytes += m_bytes.size();
        message.events.clear();
      };
      for (const Game::CombatEvent& event : m_server.Fight().Events())
      {
        if (!_shadows[bot].interest.Hears(event))
        {
          continue;
        }
        message.events.push_back(event);
        if (message.events.size() == Game::MAX_EVENTS_PER_MESSAGE)
        {
          send();
        }
      }
      if (!message.events.empty())
      {
        send();
      }
      milliseconds += MillisecondsSince(start);
      m_result->split.eventsOfOtherSize += bytes == m_bots[bot].eventBytes ? 0U : 1U;
    }
    m_result->split.eventMilliseconds.push_back(milliseconds);
  }

  CrowdScenario m_scenario;
  Game::GameServer m_server;
  std::vector<Bot> m_bots;
  CrowdResult* m_result = nullptr;
  std::vector<std::size_t> m_sites; // the sites the players hold, by their number in the arena
  std::vector<std::uint32_t> m_garrisonAt;
  std::uint32_t m_garrison = 0;
  std::optional<Routes> m_routes;
  std::vector<std::size_t> m_indexOf = std::vector<std::size_t>(std::size_t{1} << (8 * sizeof(Game::SoldierId)), 0);
  std::array<std::vector<Standing>, 16> m_stood; // the soldiers alive, at `tick % size`
  std::vector<std::byte> m_bytes;
  Game::EventsMessage m_eventsRead;
  Game::EntityGrid m_grid;
  float m_sink = 0.0f; // what the timed questions answered, so that they are asked
};

[[nodiscard]] double MeanOf(std::span<const double> _samples) noexcept
{
  double sum = 0.0;
  for (const double sample : _samples)
  {
    sum += sample;
  }
  return _samples.empty() ? 0.0 : sum / static_cast<double>(_samples.size());
}

} // namespace

CrowdResult RunCrowd(const CrowdScenario& _scenario)
{
  CrowdResult result;
  std::optional<Game::Arena> land = Game::LoadLandscapeArena(LandscapeDirectory());
  if (!land.has_value())
  {
    result.problem = "the deployed landscape was not found or was refused";
    return result;
  }
  const auto crowd = std::make_unique<Crowd>(_scenario, std::move(*land));
  crowd->Run(result);
  return result;
}

double NearestRank(std::span<const double> _samples, std::uint32_t _percent)
{
  if (_samples.empty())
  {
    return 0.0;
  }
  std::vector<double> sorted(_samples.begin(), _samples.end());
  std::ranges::sort(sorted);
  // The rank is counted from one and rounded up. In whole numbers, so that 99 of 100 is the 99th and never the 100th.
  const std::size_t percent = std::min<std::uint32_t>(_percent, 100U);
  const std::size_t rank = std::max<std::size_t>((sorted.size() * percent + 99U) / 100U, 1U);
  return sorted[rank - 1];
}

TickDebt DebtOf(std::span<const double> _stepMilliseconds) noexcept
{
  TickDebt debt;
  for (const double step : _stepMilliseconds)
  {
    const double overMilliseconds = step - MILLISECONDS_PER_TICK;
    if (overMilliseconds > 0.0)
    {
      ++debt.missedTicks;
      debt.overrunMilliseconds += overMilliseconds;
    }
    debt.lastMilliseconds = std::max(debt.lastMilliseconds + overMilliseconds, 0.0);
    debt.mostMilliseconds = std::max(debt.mostMilliseconds, debt.lastMilliseconds);
  }
  return debt;
}

std::vector<double> StepMillisecondsOf(const CrowdResult& _result)
{
  std::vector<double> steps;
  steps.reserve(_result.ticks.size());
  for (const CrowdTick& tick : _result.ticks)
  {
    steps.push_back(MillisecondsOf(tick.step));
  }
  return steps;
}

bool WriteCrowd(const std::filesystem::path& _directory, const CrowdScenario& _scenario, const CrowdResult& _result)
{
  std::error_code ignored;
  std::filesystem::create_directories(_directory, ignored);
  std::ofstream raw(_directory / (std::string(_scenario.name) + "-steps.csv"));
  raw << "tick,step_ms,awake_ai,players_alive,bodies,events,sent_bytes\n";
  for (const CrowdTick& tick : _result.ticks)
  {
    raw << tick.tick << ',' << MillisecondsOf(tick.step) << ',' << tick.awakeAi << ',' << tick.playersAlive << ',' << tick.bodies << ','
        << tick.events << ',' << tick.sentBytes << '\n';
  }

  const std::filesystem::path summaryPath = _directory / "summary.csv";
  const bool isNew = !std::filesystem::exists(summaryPath, ignored);
  std::ofstream summary(summaryPath, std::ios::app);
  if (isNew)
  {
    summary << "scenario,samples,players,players_alive_least,awake_ai_least,awake_ai_most,bodies_most,sites,ai_most_at_a_site,parties,"
               "parties_with_ways,"
               "player_deaths,step_ms_p50,step_ms_p99,step_ms_max,missed_ticks,overrun_ms,debt_ms_most,debt_ms_last,"
               "client_kb_per_s_mean,client_kb_per_s_worst,snapshot_kb_per_s_mean,event_kb_per_s_mean,client_kb_worst_second,"
               "events_per_tick,most_told,largest_datagram,join_step_ms,set_up_ticks,"
               "split_samples,split_step_ms_mean,lead_ways_ms_mean,ask_ways_ms_mean_most,interest_ms_mean,snapshot_ms_mean,event_ms_mean,"
               "simulation_ms_mean,ways_led,split_snapshots,split_snapshots_same_size,split_told_differently\n";
  }
  std::uint32_t aliveLeast = static_cast<std::uint32_t>(_scenario.players);
  std::uint32_t awakeLeast = _result.ticks.empty() ? 0U : _result.ticks.front().awakeAi;
  std::uint32_t awakeMost = 0;
  std::uint32_t bodiesMost = 0;
  double events = 0.0;
  for (const CrowdTick& tick : _result.ticks)
  {
    aliveLeast = std::min(aliveLeast, tick.playersAlive);
    awakeLeast = std::min(awakeLeast, tick.awakeAi);
    awakeMost = std::max(awakeMost, tick.awakeAi);
    bodiesMost = std::max(bodiesMost, tick.bodies);
    events += static_cast<double>(tick.events);
  }
  // Thousands of bytes a second.
  const double seconds = static_cast<double>(_result.ticks.size()) / static_cast<double>(Game::TICKS_PER_SECOND);
  const double toKilobytes = seconds > 0.0 ? 1.0 / (seconds * 1000.0) : 0.0;
  const double perClient = _result.clients.empty() ? 0.0 : toKilobytes / static_cast<double>(_result.clients.size());
  double snapshotBytes = 0.0;
  double eventBytes = 0.0;
  double allBytes = 0.0;
  std::uint64_t worstBytes = 0;
  std::uint64_t worstSecondBytes = 0;
  for (const CrowdClient& client : _result.clients)
  {
    snapshotBytes += static_cast<double>(client.snapshotBytes);
    eventBytes += static_cast<double>(client.eventBytes);
    allBytes += static_cast<double>(client.Bytes());
    worstBytes = std::max(worstBytes, client.Bytes());
    worstSecondBytes = std::max(worstSecondBytes, client.worstSecondBytes);
  }
  const std::vector<double> steps = StepMillisecondsOf(_result);
  const TickDebt debt = DebtOf(steps);
  const CrowdSplit& split = _result.split;
  const double ticks = std::max(static_cast<double>(_result.ticks.size()), 1.0);
  summary << _scenario.name << ',' << steps.size() << ',' << _scenario.players << ',' << aliveLeast << ',' << awakeLeast << ',' << awakeMost
          << ',' << bodiesMost << ',' << _result.sitesHeld << ',' << _result.mostAtASite << ',' << _result.parties << ','
          << _result.partiesWithWays << ',' << _result.playerDeaths << ',' << NearestRank(steps, 50) << ',' << NearestRank(steps, 99) << ','
          << NearestRank(steps, 100) << ',' << debt.missedTicks << ',' << debt.overrunMilliseconds << ',' << debt.mostMilliseconds << ','
          << debt.lastMilliseconds << ',' << allBytes * perClient << ',' << static_cast<double>(worstBytes) * toKilobytes << ','
          << snapshotBytes * perClient << ',' << eventBytes * perClient << ',' << static_cast<double>(worstSecondBytes) / 1000.0 << ','
          << events / ticks << ',' << _result.mostTold << ',' << _result.largestDatagram << ',' << MillisecondsOf(_result.joinStep) << ','
          << _result.setUpTicks << ',' << split.stepMilliseconds.size() << ',' << MeanOf(split.stepMilliseconds) << ','
          << MeanOf(split.leadMilliseconds) << ',' << MeanOf(split.askMilliseconds) << ',' << MeanOf(split.interestMilliseconds) << ','
          << MeanOf(split.snapshotMilliseconds) << ',' << MeanOf(split.eventMilliseconds) << ',' << MeanOf(split.simulationMilliseconds)
          << ',' << split.leads << ',' << split.snapshots << ',' << split.snapshotsOfSameSize << ',' << split.toldDifferently << '\n';
  return raw.good() && summary.good();
}

std::optional<std::string> EnvironmentOf(const char* _name)
{
#ifdef _MSC_VER
  // The library's own `getenv` is refused there as unsafe. This one hands out a copy that has to be freed.
  char* found = nullptr;
  std::size_t length = 0;
  if (_dupenv_s(&found, &length, _name) != 0)
  {
    return std::nullopt;
  }
  const std::unique_ptr<char, decltype(&std::free)> value(found, &std::free);
  const std::string text = value != nullptr ? std::string(value.get()) : std::string();
#else
  const char* value = std::getenv(_name);
  const std::string text = value != nullptr ? std::string(value) : std::string();
#endif
  return text.empty() ? std::nullopt : std::optional<std::string>(text);
}

} // namespace GameLogicTests
