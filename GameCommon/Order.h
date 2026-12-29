#pragma once

#include "Module.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Game
{

// Orders, as the server and the client both know them (ADR-037; Design/04-first-outing.md, section 4).

/// What an order asks for. Hold and Hunt come after these.
enum class OrderKind : std::uint8_t
{
  Clear,    // defeat everyone who stands at a site
  Shutdown, // cut every line that feeds a printer, which makes runners for as long as one is left (ADR-094)
  Restart,  // have every generator of a gate run at once, while soldiers come and shut them off again (ADR-096)
  Recover   // take the case from a site and carry it home, while a pack of runners comes for whoever took it (ADR-097)
};

inline constexpr OrderKind LAST_ORDER_KIND = OrderKind::Recover;

/// One line of the board: what to do, where, against how many, and for what.
struct OrderOffer
{
  OrderKind kind = OrderKind::Clear;
  std::uint8_t site = 0;     // which of `Arena::Sites()`
  std::uint8_t strength = 1; // from WEAKEST_ORDER_STRENGTH to STRONGEST_ORDER_STRENGTH
  std::uint16_t reward = 0;  // what it pays, when it is brought home to the hub

  [[nodiscard]] friend bool operator==(const OrderOffer&, const OrderOffer&) = default;
};

inline constexpr std::uint8_t WEAKEST_ORDER_STRENGTH = 1;
inline constexpr std::uint8_t STRONGEST_ORDER_STRENGTH = 5;
/// What an order pays for each point of its strength.
inline constexpr std::uint16_t REWARD_PER_STRENGTH = 100;

/// What an order that is pressed on to pays for each point of its strength: one and a half times the
/// usual (ADR-058; Design/04-first-outing.md, section 6).
inline constexpr std::uint16_t PRESS_ON_REWARD_PER_STRENGTH = 150;

/// How many offers stand on the board, where there are sites enough for them.
inline constexpr std::size_t BOARD_OFFERS = 3;

/// How far the order a player has taken has come.
enum class OrderStage : std::uint8_t
{
  None,    // no order: the board is open
  Out,     // taken, and somebody still stands at its site
  Homeward // the site is cleared: it is done when the player walks back into the hub
};

/// How the last order ended.
enum class OrderEnding : std::uint8_t
{
  None,
  Completed,
  Failed
};

/// Where the case of a Recover order is (ADR-097).
enum class CaseState : std::uint8_t
{
  None,    // no Recover order is out
  AtSite,  // where it lies at the site, and nobody has touched it
  Carried, // in the player's hands
  Down     // where the player put it down
};

inline constexpr CaseState LAST_CASE_STATE = CaseState::Down;

/// Everything a client is told about orders. It changes a few times in a minute, so it travels by
/// itself and reliably, and not in every snapshot.
struct OrderBoard
{
  std::array<OrderOffer, BOARD_OFFERS> offers{};
  std::uint8_t offerCount = 0; // how many of `offers` stand
  OrderStage stage = OrderStage::None;
  OrderOffer active; // the order that was taken, while `stage` is not None
  OrderEnding lastEnding = OrderEnding::None;
  std::uint16_t completed = 0; // how many orders the player brought home
  std::uint16_t failed = 0;
  std::uint32_t money = 0;   // what the player has (ADR-042)
  std::uint16_t lastPay = 0; // what the last order paid: nothing when it failed
  ModuleSet modules = 0;     // the modules the player has bought (ADR-045)

  // Pressing on (ADR-058). When a site is cleared the player is offered one more order from the
  // field. If it is taken, the pay of the order that is done is carried, and both are paid at the hub
  // or neither.
  bool hasFurther = false;        // `further` is offered: only while `stage` is Homeward, and once an outing
  OrderOffer further;             // the order to press on with
  std::uint16_t carried = 0;      // the pay of the order already done, while the player has pressed on
  std::uint16_t pressOffers = 0;  // how often pressing on was offered
  std::uint16_t pressesTaken = 0; // and how often it was taken

  // The jump gate (ADR-094). A trip is spent on the way to the island, and the way back is free.
  std::uint8_t gateTrips = 0;
  std::uint8_t gateSite = 0; // the island that the hub's gate leads to next, by its number in `Arena::Sites`
  // Of a Shutdown or a Restart that is out: a bit for each of `SiteDesc::feeds`, in their order, that is cut or runs.
  std::uint8_t feedsDone = 0;
  std::uint8_t feedsAtRisk = 0;  // of those that run, the ones that a soldier is shutting off
  std::uint8_t workQuarters = 0; // how far the cut or the start that is being made has come, in quarters of the time it takes

  // Of a Recover that is out (ADR-097): where its case is. The place is where it lies, and means nothing while it is carried.
  CaseState caseState = CaseState::None;
  float caseXMeters = 0.0f;
  float caseZMeters = 0.0f;
  // Its pack was released, and the place it came from (ADR-109). From the first lift of the case until the order ends.
  bool packIsOut = false;
  float packXMeters = 0.0f;
  float packZMeters = 0.0f;

  [[nodiscard]] friend bool operator==(const OrderBoard&, const OrderBoard&) = default;
};

/// How many trips through the gate a player starts with, and the most it can save up. One is earned with each
/// order that is brought home from far out (ADR-094).
inline constexpr std::uint8_t FIRST_GATE_TRIPS = 1;
inline constexpr std::uint8_t MOST_GATE_TRIPS = 9;
/// Whoever is this close to the middle of an open gate goes through it.
inline constexpr float GATE_REACH_METERS = 1.6f;
/// A player this close to the end of a feed cuts it, and one this close to a generator starts it, as a soldier shuts it
/// off. Both are about three meters wide.
inline constexpr float FEED_REACH_METERS = 3.2f;
inline constexpr std::uint8_t WORK_QUARTERS = 4;

/// A player this close to the middle of the case can lift it (ADR-097): within arm's length of it.
inline constexpr float CASE_REACH_METERS = 2.5f;
/// How far behind the player's feet the middle of a case that is put down lies (ADR-108): clear of the legs.
inline constexpr float CASE_BEHIND_METERS = 0.5f;

/// A player this close to the middle of the terminal can use it. The terminal is 1.2 meters wide, so
/// this is about two meters from its face.
inline constexpr float TERMINAL_REACH_METERS = 3.0f;

} // namespace Game
