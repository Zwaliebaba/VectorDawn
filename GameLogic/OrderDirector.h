#pragma once

#include "Arena.h"
#include "Order.h"
#include "OrderDesk.h"
#include "Random.h"
#include "RunnerAi.h"
#include "Simulation.h"
#include "SoldierAi.h"
#include "Tuning.h"
#include "WayField.h"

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

/// Runs the orders around the simulation (ADR-037): keeps the
/// board, stands a garrison at the site of the order that is taken, wakes it when the player comes,
/// thinks for those of it that are awake, and decides when the order is done, brought home or failed.
/// It reaches the simulation only through `Spawn`, `Place`, `Restore` and `Command`.
///
/// The garrison defends its site (ADR-043): the riflemen are posted at the cover that stands there
/// and fight from behind it, and the runners wait out of sight behind a building until the player is
/// close. At a nest there are only runners, in packs around the fabricator (ADR-092). Nobody walks out to meet the player.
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

  /// How often the player may still go through the hub's gate, as it was kept from an earlier run.
  void SetGateTrips(std::uint8_t _trips) noexcept;
  [[nodiscard]] std::uint8_t GateTrips() const noexcept
  {
    return m_board.gateTrips;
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
    std::uint32_t downTicks = 0; // how long it has lain, for a runner of a printer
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

  // The gate and the island behind it (ADR-094). Whoever walks into the hub's gate with a trip left and no order
  // out is at the printer, with the order to stop it; whoever walks into the island's gate is back at the hub.
  void StepGates(Simulation& _simulation);
  void StepPrinter(Simulation& _simulation);
  void StepCut(const Soldier* _player);
  void Print(Simulation& _simulation);
  [[nodiscard]] std::size_t AddRunner(Simulation& _simulation, float _xMeters, float _zMeters);

  OrderTuning m_tuning;
  Random m_random;
  OrderDesk m_desk;
  SoldierId m_player;
  std::vector<Arena::SiteDesc> m_sites;
  Arena::HubDesc m_hub;
  Arena::StartDesc m_start;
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

  std::optional<std::size_t> m_printer; // which site the gate leads to, when the land has both its gates
  bool m_clearedFar = false;            // of the orders that are out, one far from the hub is done: brought home, it earns a trip
  std::uint32_t m_ticksUntilPrint = 0;
  std::size_t m_feedAtHand = 0; // the feed that is being cut, and for how long
  std::uint32_t m_cutTicks = 0;
};

} // namespace Game
