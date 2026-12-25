#pragma once

#include "Arena.h"
#include "Order.h"
#include "OrderDesk.h"
#include "Random.h"
#include "RunnerAi.h"
#include "Simulation.h"
#include "SiteKit.h"
#include "SoldierAi.h"
#include "Tuning.h"
#include "WayField.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Game
{

/// How orders are run. Every number is a starting value, to be tuned in play.
struct OrderTuning
{
  // A group of riflemen stands still until the player is this close to one of it. A hit on any
  // rifleman wakes them all.
  float wakeMeters = 30.0f;
  // The runners wait behind a building until the player is this close to one of them, or one of
  // them is hit. A runner covers it in under two seconds: from further off a pack is shot before it arrives.
  float runnerWakeMeters = 14.0f;
  // At a nest there is nothing but runners, in packs around the fabricator. They stand in the open and
  // come one pack after the other, so each wakes from further off: under four seconds before it arrives.
  float packWakeMeters = 30.0f;
  // Where the site has no cover to post anyone at: the groups stand this far from the middle of the
  // pad, spread around it. Their members stand this far apart, and so do the runners behind their building.
  float ringMeters = 14.0f;
  float spacingMeters = 2.5f;
  // How long the player stays down before reappearing at the hub.
  std::uint32_t playerRespawnTicks = 3 * TICKS_PER_SECOND;
  // An order that is not brought home in fifteen minutes has failed. It ends an order that was walked
  // away from, and is not meant to press anyone (Design/04-first-outing.md, section 4).
  std::uint32_t limitTicks = 15 * 60 * TICKS_PER_SECOND;
  SoldierAiTuning soldier;
  RunnerAiTuning runner;
  // The printer of an island (ADR-094). It makes a runner this often with every feed whole, and slower by this
  // share for each that is cut, while fewer than `mostPrinted` of them stand. A cut takes this long, and is
  // begun anew by whoever steps away from it.
  std::uint32_t printTicks = 5 * TICKS_PER_SECOND;
  float slowerPerCut = 0.4f;
  std::uint32_t mostPrinted = 6;
  std::uint32_t cutTicks = 4 * TICKS_PER_SECOND;
  // The station of an island (ADR-096). A generator is started in this time and shut off in this time, each begun anew
  // when whoever does it steps away. A soldier is stood up this often, at the strength in the middle of the range, while
  // fewer stand than the strength of the order says. Every other one of them goes for the generators.
  std::uint32_t startTicks = 3 * TICKS_PER_SECOND;
  std::uint32_t shutTicks = 3 * TICKS_PER_SECOND;
  std::uint32_t reliefTicks = 10 * TICKS_PER_SECOND;
  // A Recover order (ADR-097). The pack comes from a fabricator that stands ahead of the carrier: no further than
  // this from the straight way home from the case, at least this share of that way along it, and no nearer to the case
  // than the third. Measured, a pack that comes from behind or from the side reaches nobody who shoots back, and one
  // that is on the carrier at once is no chase.
  float packFromWayMeters = 60.0f;
  float packAlongWayShare = 0.15f;
  float packFromCaseMeters = 40.0f;
  std::uint64_t seed = 0x4F5244455253ULL;
};

/// Who stands at the site of an order.
struct GarrisonDesc
{
  std::uint32_t riflemen = 0;
  std::uint32_t runners = 0;
};

/// The garrison an order's strength buys: a runner costs 1 and a rifleman 2, from budgets of 4, 6, 9,
/// 12 and 16 (Design/04-first-outing.md, section 4). There is no marksman yet, so the strengths that
/// would have one spend its share on a rifleman and a runner.
[[nodiscard]] GarrisonDesc GarrisonOf(std::uint8_t _strength) noexcept;

/// The garrison of a nest (ADR-092): misprints only. Fewer than the budget would buy, since nobody of them keeps their distance.
[[nodiscard]] GarrisonDesc NestGarrisonOf(std::uint8_t _strength) noexcept;

/// The pack that comes for whoever lifts the case of a Recover order of this strength (ADR-097): the whole budget of a
/// garrison of that strength, spent on runners at 1 each (Design/04-first-outing.md, section 4).
[[nodiscard]] std::uint32_t PackOf(std::uint8_t _strength) noexcept;

/// Where the case of a site lies: the middle of the case its kit has, or of the pad where it has none.
[[nodiscard]] DirectX::XMFLOAT2 CasePlaceOf(const Arena& _arena, const Arena::SiteDesc& _site) noexcept;

/// The fabricator the pack of a Recover order for a site is released from (ADR-097): the one nearest to the straight way
/// from the case to the hub, of those that stand ahead of whoever carries the case home as `OrderTuning` says. A site
/// that has none gets no Recover order.
[[nodiscard]] std::optional<DirectX::XMFLOAT2> PackPlaceOf(const Arena& _arena, const Arena::SiteDesc& _site,
                                                           const OrderTuning& _tuning = {});

/// Runs the orders around the simulation (ADR-037): keeps the
/// board, stands a garrison at the site of the order that is taken, wakes it when the player comes,
/// thinks for those of it that are awake, and decides when the order is done, brought home or failed.
/// It reaches the simulation only through `Spawn`, `Place`, `Restore` and `Command`.
///
/// The garrison defends its site (ADR-043): the riflemen are posted at the cover that stands there
/// and fight from behind it, and the runners wait out of sight behind a building until the player is
/// close. At a nest there are only runners, in packs around the fabricator (ADR-092). Nobody walks out to meet the player.
///
/// A Recover order has no garrison (ADR-097): its case lies at the site, and when the player lifts it a pack of runners
/// is released from a fabricator near the way home. The order is done when the case is carried into the hub.
class OrderDirector
{
public:
  /// `_arena` must have a hub and at least one site.
  OrderDirector(SoldierId _player, const Arena& _arena, const OrderTuning& _tuning = {});

  /// Decide for one tick. Call it before each `Simulation::Step`.
  void Step(Simulation& _simulation);

  /// The player asks for the offer at `_offer`, which it saw as `_seen`. It is given when no order is
  /// out, the player is alive and within reach of the terminal, and that offer still stands.
  [[nodiscard]] bool Take(std::size_t _offer, const OrderOffer& _seen, Simulation& _simulation);

  /// The player presses on (ADR-058): it takes the further order the board offers, which it saw as
  /// `_seen`. It is given when the site of the order that is out is cleared, the player is alive and
  /// the further order still stands. The pay of the order that is done is carried from then on.
  [[nodiscard]] bool PressOn(const OrderOffer& _seen, Simulation& _simulation);

  /// The player asks to lift the case of the Recover order that is out, or to put it down (ADR-097). It is lifted when
  /// the player is alive and within reach of it, and put down where the player stands. The first lift releases the pack.
  [[nodiscard]] bool HandleCase(bool _lifts, Simulation& _simulation);

  /// What the player has, as it was kept from an earlier run. An order that is brought home adds its reward.
  void SetMoney(std::uint32_t _money) noexcept;
  [[nodiscard]] std::uint32_t Money() const noexcept
  {
    return m_board.money;
  }

  /// The modules the player has, as they were kept from an earlier run. The player's body is fitted with them.
  void SetModules(ModuleSet _modules, Simulation& _simulation);
  [[nodiscard]] ModuleSet Modules() const noexcept
  {
    return m_board.modules;
  }
  /// The player asks to buy a module (ADR-045). It is sold when the player is alive and within reach
  /// of the terminal, does not own it and has its price, whether an order is out or not.
  [[nodiscard]] bool Buy(ModuleKind _module, Simulation& _simulation);

  /// How often the player may still go through the hub's gate and which island it leads to next, as they were kept from
  /// an earlier run.
  void SetGate(std::uint8_t _trips, std::uint8_t _nextIsland) noexcept;
  [[nodiscard]] std::uint8_t GateTrips() const noexcept
  {
    return m_board.gateTrips;
  }
  /// Which island is next, counted from the first. The gate leads to them in turn.
  [[nodiscard]] std::uint8_t NextIsland() const noexcept
  {
    return m_nextIsland;
  }

  /// Hand over the ways of this arena, worked out beforehand. Making them takes tens of milliseconds
  /// in a build without optimization, which is a step that is felt when it falls in a fight.
  void GiveWays(WayField&& _ways);

  void SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept;
  void SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept;

  /// What a client is told.
  [[nodiscard]] const OrderBoard& Board() const noexcept
  {
    return m_board;
  }
  /// Counts up whenever `Board` changes, so that it is sent when it has and not otherwise.
  [[nodiscard]] std::uint32_t Revision() const noexcept
  {
    return m_revision;
  }
  /// How many of the garrison still stand.
  [[nodiscard]] std::uint32_t Standing() const noexcept
  {
    return m_standing;
  }
  [[nodiscard]] std::uint32_t PlayerDeaths() const noexcept
  {
    return m_playerDeaths;
  }
  /// The garrison of the order that is out: its riflemen, then its runners.
  [[nodiscard]] std::vector<SoldierId> Garrison() const;
  /// Every body that was ever stood up for this player, out at a site or not: what leaves the fight
  /// when the player does.
  [[nodiscard]] std::vector<SoldierId> Bodies() const;
  /// Whether a body of the garrison has been woken.
  [[nodiscard]] bool IsAwake(SoldierId _id) const noexcept;

private:
  struct Guard
  {
    SoldierId id = 0;
    std::size_t group = 0;
    float postXMeters = 0.0f; // where it stands until it is woken
    float postZMeters = 0.0f;
    std::uint32_t downTicks = 0; // how long it has lain, on an island where bodies are stood up again
    bool goesForFeeds = false;   // at a station: for the generators, and not for the player
    float pointsLastTick = 0.0f; // its shield and plating together, to tell that it was hit
  };
  // Where one of the garrison is posted.
  struct Post
  {
    float xMeters = 0.0f;
    float zMeters = 0.0f;
    float yawRadians = 0.0f; // the way it looks while nothing happens
  };

  // The cover that stands on the ground of a site, the most useful to a rifleman first.
  [[nodiscard]] std::vector<Box> CoverOf(const Simulation& _simulation, const Arena::SiteDesc& _site);
  void Stand(Simulation& _simulation, Guard& _guard, std::size_t _group, const Post& _post, float _strength);

  void StepPlayer(Simulation& _simulation);
  void StandGarrison(Simulation& _simulation);
  void WakeGroups(const Simulation& _simulation, const Soldier* _player);
  void LeadWays(const Simulation& _simulation, const Soldier& _player);
  void End(OrderEnding _ending, Simulation& _simulation);
  // Take the garrison out of the fight: whoever of it stands, and the count of who is out.
  void Dismiss(Simulation& _simulation);
  // The order to press on with from the site of the one that is out, if there is another site.
  [[nodiscard]] std::optional<OrderOffer> FurtherOrder() const noexcept;
  void ShowOffers() noexcept;

  // The gate and the islands behind it (ADR-094). Whoever walks into the hub's gate with a trip left and no order out
  // is on the next island, with the order that is done there; whoever walks into the gate of an island is back at the hub.
  void StepGates(Simulation& _simulation);
  void Jump(Simulation& _simulation);
  void ShowGate() noexcept;
  void StepPrinter(Simulation& _simulation);
  // Cut the feed or start the generator the player stands at, for this long.
  void StepWork(const Soldier* _player, std::uint32_t _ticks);
  // Count who of the bodies that were stood up on an island stands, and how long the others have lain.
  void CountStanding(const Simulation& _simulation, std::vector<Guard>& _guards, std::size_t _out);
  // Which body is stood up next on an island: one that has lain long enough, or the one after the last.
  [[nodiscard]] static std::size_t NextBody(const std::vector<Guard>& _guards, std::size_t _out) noexcept;
  // Where it comes out: about the middle of the site.
  [[nodiscard]] Post DoorstepOf(const Simulation& _simulation, const Arena::SiteDesc& _site);
  void StepStation(Simulation& _simulation);
  // A Recover order (ADR-097): lay the case out, release the pack, and think for it until the case is home.
  void LayCase();
  void ReleasePack(Simulation& _simulation);
  void StepRecover(Simulation& _simulation);
  void StepShutting(const Simulation& _simulation);
  void PostSoldier(Simulation& _simulation);
  // The generator the soldiers go for, and the way there. None while no generator runs.
  [[nodiscard]] std::optional<SoldierErrand> LeadErrand(const Simulation& _simulation);
  void Print(Simulation& _simulation);
  void AddRifleman(Simulation& _simulation, const Arena::SiteDesc& _site);
  [[nodiscard]] std::size_t AddRunner(Simulation& _simulation, float _xMeters, float _zMeters);

  OrderTuning m_tuning;
  Random m_random;
  OrderDesk m_desk;
  SoldierId m_player;
  std::vector<Arena::SiteDesc> m_sites;
  Arena::HubDesc m_hub;
  Arena::StartDesc m_start;
  std::vector<DirectX::XMFLOAT2> m_casePlaces;                // where the case of each site lies
  std::vector<std::optional<DirectX::XMFLOAT2>> m_packPlaces; // the fabricator the pack of each site comes from, where it has one
  OrderBoard m_board;
  std::uint32_t m_revision = 1;

  // Every body ever stood up, kept to be stood up again. The first `m_riflemenOut` and `m_runnersOut`
  // are the garrison of the order that is out.
  std::vector<Guard> m_riflemen;
  std::vector<SoldierAi> m_minds; // one for each of `m_riflemen`
  std::vector<Guard> m_runners;
  std::vector<RunnerAi> m_runnerMinds; // one for each of `m_runners`
  std::size_t m_riflemenOut = 0;
  std::size_t m_runnersOut = 0;
  std::vector<bool> m_groupAwake;
  std::optional<WayField> m_ways; // the ways on foot to the player, made when the first rifleman wakes unless they were given
  std::uint32_t m_ticksUntilWays = 0;
  std::uint32_t m_standing = 0;
  std::uint32_t m_orderTicks = 0;
  std::uint32_t m_playerDownTicks = 0;
  std::uint32_t m_playerDeaths = 0;

  struct Island
  {
    std::size_t site = 0;
    Arena::GateDesc gate;
  };
  std::vector<Island> m_islands; // the sites the hub's gate leads to in turn, when the land has both gates
  std::uint8_t m_nextIsland = 0;
  bool m_clearedFar = false;           // of the orders that are out, one far from the hub is done: brought home, it earns a trip
  std::uint32_t m_ticksUntilPrint = 0; // or until a station stands the next soldier up
  std::size_t m_feedAtHand = 0;        // the feed that is being cut, and for how long
  std::uint32_t m_workTicks = 0;
  std::array<std::uint32_t, MOST_FEEDS> m_shutTicks{}; // how long a soldier has stood at each generator that runs
  std::optional<std::size_t> m_errandFeed;             // the generator the soldiers go for
  std::optional<WayField> m_errandWays;                // and the ways there
  DirectX::XMFLOAT3 m_errandPlace{};
  bool m_nextGoesForFeeds = true;
  bool m_packIsOut = false; // of a Recover order: the case was lifted once, and its pack released
};

} // namespace Game
