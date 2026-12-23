#pragma once

#include <DirectXMath.h>

#include "EntityGrid.h"
#include "Interest.h"
#include "OrderDirector.h"
#include "Protocol.h"
#include "Save.h"
#include "Simulation.h"
#include "SnapshotEncoder.h"
#include "Transport.h"
#include "WaveDirector.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace Game
{

/// The most inputs the server keeps waiting for one client. A burst beyond it loses its oldest ticks, so that
/// a client can neither fall far behind the fight nor save moves up and spend them at once.
inline constexpr std::size_t MAX_WAITING_INPUTS = 3;

/// The most clients the server holds at once. One more is turned away at the door.
inline constexpr std::size_t MAX_SESSIONS = 250;

/// The server: the fight, what the fight is about, and the clients that play in it. A client is told of
/// the bodies within `INTEREST_METERS` of its own and of nobody else (ADR-057). Each connection has a
/// session of its own (ADR-055): its player, the inputs that wait for it, and what its fight is about. On
/// ground with a hub and sites that is orders (ADR-037), and every player has a board and a garrison of
/// their own; anywhere else it is the MVP's endless waves. The server talks to a client through the
/// transport seam and by no other path, so it runs the same whether a client is in this process or not (ADR-015).
///
/// It belongs to one thread, which calls `Step` thirty times a second.
class GameServer
{
public:
  /// `_save` is the file a player's money is kept in from one run to the next (ADR-042). It is read
  /// here and written whenever the money changes. It belongs to the first player this server welcomes,
  /// and nobody else keeps anything. Without one nothing is kept.
  explicit GameServer(Arena _arena, const WaveTuning& _waves = {}, std::filesystem::path _save = {});

  /// A client has connected. The server keeps the connection until it has closed, and then lets it go.
  /// False when the server is full: the connection is let go at once.
  bool Attach(std::unique_ptr<Neuron::Transport> _client);

  /// One tick: take in what the clients sent, step the fight once, and tell each client how it stands.
  /// Nothing moves while nobody plays.
  void Step();

  /// Give the soldiers other numbers to fight by, in the fights that are on and in those to come.
  void SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept;
  /// The same for the runners.
  void SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept;

  [[nodiscard]] const Simulation& Fight() const noexcept
  {
    return m_simulation;
  }
  /// How many connections are held, whether they have said hello or not.
  [[nodiscard]] std::size_t Sessions() const noexcept
  {
    return m_sessions.size();
  }
  /// The bodies a client was told of in the last step, the nearest first, and none for one that does not play.
  [[nodiscard]] std::span<const Interest::Held> ToldOf(std::size_t _session = 0) const noexcept
  {
    return _session < m_sessions.size() ? m_sessions[_session]->interest.Bodies() : std::span<const Interest::Held>{};
  }
  /// How many of them play.
  [[nodiscard]] std::size_t Players() const noexcept;
  /// The soldier a client plays, or zero while it does not play. Sessions are counted from zero in the
  /// order they connected, among those still held.
  [[nodiscard]] SoldierId Player(std::size_t _session = 0) const noexcept
  {
    return _session < m_sessions.size() ? m_sessions[_session]->player : SoldierId{0};
  }
  /// The waves of a client, or null while it does not play or its fight is about orders.
  [[nodiscard]] const WaveDirector* Waves(std::size_t _session = 0) const noexcept
  {
    if (_session >= m_sessions.size())
    {
      return nullptr;
    }
    const Session& session = *m_sessions[_session];
    return session.waves.has_value() ? &*session.waves : nullptr;
  }
  /// The orders of a client, or null while it does not play or the ground has no hub to take them at.
  [[nodiscard]] const OrderDirector* Orders(std::size_t _session = 0) const noexcept
  {
    if (_session >= m_sessions.size())
    {
      return nullptr;
    }
    const Session& session = *m_sessions[_session];
    return session.orders.has_value() ? &*session.orders : nullptr;
  }

private:
  struct WaitingInput
  {
    std::uint32_t clientTick = 0;
    InputFrame frame;
  };

  // One client: its connection, its player, and what its fight is about. It stays where it was made.
  struct Session
  {
    Session() = default;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    std::unique_ptr<Neuron::Transport> link;
    SoldierId player = 0;
    std::optional<WaveDirector> waves;
    std::optional<OrderDirector> orders;
    std::deque<WaitingInput> waiting;
    InputFrame lastFrame;
    std::uint32_t newestClientTickTaken = 0;
    std::uint32_t lastClientTickApplied = 0;
    std::uint32_t newestServerTickSeen = 0; // the newest snapshot the client has said it holds
    SnapshotEncoder snapshots;              // what it was sent, to send the next as what changed since
    std::uint32_t boardRevisionSent = 0;
    bool keepsSave = false; // the one player whose money goes to the file
    Interest interest;      // whom it is told of this tick
  };

  void LetGoOfTheClosed();
  void TakeMessages(Session& _session);
  void TakeHello(Session& _session, const HelloMessage& _hello);
  void TakeInput(Session& _session, const InputMessage& _input) const;
  [[nodiscard]] SoldierCommand NextCommand(Session& _session) const;
  void StepFightOf(Session& _session);
  [[nodiscard]] DirectX::XMFLOAT3 FreeSpotAtStart() const noexcept;
  void SendSnapshot(Session& _session);
  void SendEvents(const Session& _session);
  void SendBoard(Session& _session);

  Simulation m_simulation;
  WaveTuning m_waveTuning;
  std::optional<WayField> m_waysReady; // made before anyone plays, and copied for the orders of each player
  std::filesystem::path m_savePath;
  Save m_save; // as it is in the file
  bool m_saveTaken = false;
  std::vector<std::unique_ptr<Session>> m_sessions; // in the order they connected
  EntityGrid m_grid;                                // every body by its index among the fight's soldiers, as of the last step
  std::vector<std::byte> m_bytes;                   // kept between sends so that a tick allocates nothing once it has grown
};

} // namespace Game
