#pragma once

#include "Module.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Game
{

// Orders, as the server and the client both know them (ADR-037; Design/04-first-outing.md, section 4).

/// What an order asks for. Recover, Hold and Hunt come after this one.
enum class OrderKind : std::uint8_t
{
  Clear // defeat everyone who stands at a site
};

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

  [[nodiscard]] friend bool operator==(const OrderBoard&, const OrderBoard&) = default;
};

/// A player this close to the middle of the terminal can use it. The terminal is 1.2 meters wide, so
/// this is about two meters from its face.
inline constexpr float TERMINAL_REACH_METERS = 3.0f;

} // namespace Game
