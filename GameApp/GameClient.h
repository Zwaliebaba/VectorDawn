#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "CombatEvent.h"
#include "Motion.h"
#include "Order.h"
#include "Protocol.h"
#include "SnapshotDecoder.h"
#include "Transport.h"
#include "Vitals.h"
#include "Weapon.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>

namespace Game
{

// How far behind the newest snapshot the other soldiers are drawn, so that there is nearly always a
// snapshot on each side of the moment drawn to interpolate between. Two ticks rides out one lost datagram.
inline constexpr double VIEW_DELAY_TICKS = 2.0;
// The part of its error the view clock makes up each tick. Small, so that jitter in the arrival of
// snapshots does not show as jitter in the soldiers drawn from them.
inline constexpr double VIEW_PULL_PER_TICK = 0.1;
// Past this error the view clock jumps: the connection stalled, and gliding back would take seconds.
inline constexpr double VIEW_SNAP_TICKS = 4.0;
// Inputs the server has not confirmed are kept to be played again. About two seconds; past that the oldest go.
inline constexpr std::size_t MAX_UNCONFIRMED_INPUTS = 64;
inline constexpr std::size_t MAX_KEPT_SNAPSHOTS = 32;
// A shot shown ahead of the server is given up on when the server has played this many inputs past the one
// that fired it and has still not told of it. The word of it may be sent again and come late, so this is long.
inline constexpr std::uint32_t SHOT_CONFIRM_TICKS = 30;

/// What the player asks for in one tick: the move, the weapon in hand, and where its shot is to go.
struct PlayerInput
{
  MoveInput move;
  WeaponKind weapon = WeaponKind::PulseRifle;
  float aimYawOffsetRadians = 0.0f; // from `AimThroughCrosshair`
  float aimPitchOffsetRadians = 0.0f;
};

/// The client's side of the fight, without anything that draws (ADR-016). It moves the player's own
/// soldier at once, with the function the server will move it with, and puts right what the server saw
/// differently. Everyone else it shows a little in the past, between two snapshots.
///
/// It belongs to one thread, which calls `Step` thirty times a second and may ask for the picture between steps.
class GameClient
{
public:
  explicit GameClient(Arena _arena);

  /// The connection to the server. The caller keeps it alive for as long as the client is stepped.
  void Attach(Neuron::Transport& _server) noexcept
  {
    m_server = &_server;
  }

  /// One tick: take in what the server sent, play this tick's input on the player's own soldier, and send it.
  void Step(const PlayerInput& _input);

  /// False until the server has shown this client the fight.
  [[nodiscard]] bool IsPlaying() const noexcept
  {
    return !m_snapshots.empty();
  }
  /// Why the server did not let this client in, when it did not (ADR-063). Nothing follows a refusal.
  [[nodiscard]] const std::optional<RefusalReason>& Refusal() const noexcept
  {
    return m_refusal;
  }
  [[nodiscard]] SoldierId Own() const noexcept
  {
    return m_own;
  }
  /// The player's own soldier as predicted, after the last step.
  [[nodiscard]] const MotionState& OwnMotion() const noexcept
  {
    return m_motion;
  }
  /// The player's own health as of the newest snapshot. It is not predicted.
  [[nodiscard]] const Vitals& OwnVitals() const noexcept
  {
    return m_vitals;
  }
  /// How the fight stands as of the newest snapshot.
  struct Standing
  {
    std::uint32_t soldiers = 0;     // how many of the garrison still stand
    std::uint32_t playerDeaths = 0; // how often the player has fallen
  };
  [[nodiscard]] const Standing& FightStanding() const noexcept
  {
    return m_standing;
  }
  /// Where to draw the player's own soldier part of the way from the last step to the next, from 0 to 1.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV OwnFeet(float _stepFraction) const noexcept;

  /// The other soldiers as they are to be drawn part of the way from the last step to the next. Replaces `_outSoldiers`.
  void Others(float _stepFraction, std::vector<SoldierView>& _outSoldiers) const;

  /// The other soldiers as the newest snapshot has them, ahead of where they are drawn: how hurt each is by now.
  [[nodiscard]] std::span<const SoldierView> NewestOthers() const noexcept
  {
    return m_snapshots.empty() ? std::span<const SoldierView>{} : std::span<const SoldierView>(m_snapshots.back().others);
  }

  /// What happened since the step before the last one. Each event is here for one step. It is what the
  /// server reported, but for the player's own shots: such a shot is here in the step that fires it, and
  /// the server's word of it is not handed over again (ADR-098). What a shot hits only the server says.
  [[nodiscard]] const std::vector<CombatEvent>& Events() const noexcept
  {
    return m_events;
  }

  /// Whether the player's own shot among `Events` is one the server has not told of yet.
  [[nodiscard]] bool FiredAhead() const noexcept
  {
    return m_firedAhead;
  }

  /// The offers and the order taken, as the server last told them. Empty on ground that has no orders.
  [[nodiscard]] const OrderBoard& Board() const noexcept
  {
    return m_board;
  }
  /// Ask the server for the offer at `_offer` of the board, as it shows here. Whether it is given
  /// shows on the board that comes back: the server decides, and it does not say no.
  void TakeOrder(std::size_t _offer);
  /// Ask the server to sell a module. Whether it did shows on the board that comes back.
  void BuyModule(ModuleKind _module);
  /// Ask the server for the further order the board offers. Whether it gave it shows on the board that comes back.
  void PressOn();
  /// Ask the server to lift the case of the Recover order that is out, or to put it down (ADR-097). Whether it did
  /// shows on the board that comes back.
  void HandleCase(bool _lifts);

  /// The moment of the server's fight the others are drawn at, in server ticks, as of the last step.
  [[nodiscard]] double ViewTicks() const noexcept
  {
    return m_viewTicks;
  }
  /// How many ticks the player's own soldier is played ahead of what the server has shown of it: the inputs
  /// sent and not yet seen played in a snapshot, so the trip there and back. Times `TICK_SECONDS` it is the
  /// time by which whatever the server reports is already old to this player.
  [[nodiscard]] std::uint32_t LeadTicks() const noexcept
  {
    return static_cast<std::uint32_t>(m_unconfirmed.size());
  }
  /// How often a snapshot disagreed with what was predicted. A measure of the network and of the code, for tuning.
  [[nodiscard]] std::uint32_t Corrections() const noexcept
  {
    return m_corrections;
  }

private:
  struct PlayedInput
  {
    std::uint32_t clientTick = 0;
    InputFrame frame;
  };

  struct KeptSnapshot
  {
    std::uint32_t serverTick = 0;
    std::vector<SoldierView> others; // in the order of their numbers
  };

  /// Move the player's own body by the tick `_frame` was the input of, as the server will.
  void Predict(const InputFrame& _frame) noexcept;
  /// Fire the player's weapon in the tick `_frame` was the input of, when the server will.
  void PredictShot(const InputFrame& _frame);
  void TakeEvents(const std::vector<CombatEvent>& _events);
  void TakeMessages();
  void TakeSnapshot(SnapshotMessage& _snapshot);
  void AdvanceView() noexcept;
  void SendInput();

  Arena m_arena;
  Neuron::Transport* m_server = nullptr;
  SoldierId m_own = 0;
  MotionState m_motion;
  Vitals m_vitals;
  Standing m_standing;
  OrderBoard m_board;
  DirectX::XMFLOAT3 m_feetBeforeStep{};
  std::deque<PlayedInput> m_unconfirmed; // oldest first
  std::deque<InputFrame> m_recent;       // newest first, the frames the next datagram repeats
  std::deque<KeptSnapshot> m_snapshots;  // oldest first
  SnapshotDecoder m_decoder;             // puts each snapshot together from what changed since one it holds
  std::vector<CombatEvent> m_events;
  std::deque<std::uint32_t> m_shotsAhead; // the client ticks of the shots the server has not told of yet, oldest first
  std::vector<std::byte> m_bytes;
  double m_viewTicks = 0.0;
  std::uint32_t m_clientTick = 0;
  std::uint32_t m_lastTickApplied = 0; // the newest of the client ticks the server has played
  std::uint32_t m_corrections = 0;
  std::uint8_t m_ticksUntilShot = 0;
  bool m_firedAhead = false;
  bool m_saidHello = false;
  std::optional<RefusalReason> m_refusal;
  bool m_viewStarted = false;
};

} // namespace Game
