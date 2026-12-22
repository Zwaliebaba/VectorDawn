#pragma once

#include "OrderDirector.h"
#include "Protocol.h"
#include "Save.h"
#include "Simulation.h"
#include "Transport.h"
#include "WaveDirector.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <optional>
#include <vector>

namespace Game
{

/// The most inputs the server keeps waiting for one client. A burst beyond it loses its oldest ticks, so that
/// a client can neither fall far behind the fight nor save moves up and spend them at once.
inline constexpr std::size_t MAX_WAITING_INPUTS = 3;

/// The server: the fight, what the fight is about, and the one client that plays in it. On ground with
/// a hub and sites the fight is about orders (ADR-037); anywhere else it is the MVP's endless waves. It talks to that
/// client through the transport seam and by no other path, so it runs the same whether the client is in
/// this process or not (ADR-015).
///
/// It belongs to one thread, which calls `Step` thirty times a second.
class GameServer
{
public:
  /// `_save` is the file the player's money is kept in from one run to the next (ADR-042). It is read
  /// here and written whenever the money changes. Without one nothing is kept.
  explicit GameServer(Arena _arena, const WaveTuning& _waves = {}, std::filesystem::path _save = {});

  /// The connection of the one client. The caller keeps it alive for as long as the server is stepped.
  void Attach(Neuron::Transport& _client) noexcept
  {
    m_client = &_client;
  }

  /// One tick: take in what the client sent, step the fight once, and tell the client how it stands.
  /// Nothing moves until a client has said hello, or once it has gone.
  void Step();

  /// Give the soldiers other numbers to fight by, in the fight that is on and in the one to come.
  void SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept
  {
    m_waveTuning.soldier = _tuning;
    if (m_waves.has_value())
    {
      m_waves->SetSoldierTuning(_tuning);
    }
    if (m_orders.has_value())
    {
      m_orders->SetSoldierTuning(_tuning);
    }
  }

  /// The same for the runners.
  void SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept
  {
    m_waveTuning.runner = _tuning;
    if (m_waves.has_value())
    {
      m_waves->SetRunnerTuning(_tuning);
    }
    if (m_orders.has_value())
    {
      m_orders->SetRunnerTuning(_tuning);
    }
  }

  /// Send runners with the soldiers, or soldiers alone, from the next wave on.
  void SetMixesRunners(bool _mixesRunners) noexcept
  {
    m_waveTuning.mixesRunners = _mixesRunners;
    if (m_waves.has_value())
    {
      m_waves->SetMixesRunners(_mixesRunners);
    }
  }

  [[nodiscard]] const Simulation& Fight() const noexcept
  {
    return m_simulation;
  }
  /// The soldier the client plays, or zero while nobody plays.
  [[nodiscard]] SoldierId Player() const noexcept
  {
    return m_player;
  }
  /// The waves, or null while nobody plays or the fight is about orders.
  [[nodiscard]] const WaveDirector* Waves() const noexcept
  {
    return m_waves.has_value() ? &*m_waves : nullptr;
  }
  /// The orders, or null while nobody plays or the ground has no hub to take them at.
  [[nodiscard]] const OrderDirector* Orders() const noexcept
  {
    return m_orders.has_value() ? &*m_orders : nullptr;
  }

private:
  struct WaitingInput
  {
    std::uint32_t clientTick = 0;
    InputFrame frame;
  };

  void TakeMessages();
  void TakeHello(const HelloMessage& _hello);
  void TakeInput(const InputMessage& _input);
  [[nodiscard]] SoldierCommand NextCommand();
  void SendSnapshot();
  void SendEvents();
  void SendBoard();

  Simulation m_simulation;
  WaveTuning m_waveTuning;
  std::optional<WaveDirector> m_waves;
  std::optional<OrderDirector> m_orders;
  std::optional<WayField> m_waysReady; // made before anyone plays, and handed to the orders
  std::filesystem::path m_savePath;
  Save m_save; // as it is in the file
  std::uint32_t m_boardRevisionSent = 0;
  Neuron::Transport* m_client = nullptr;
  SoldierId m_player = 0;
  std::deque<WaitingInput> m_waiting;
  InputFrame m_lastFrame;
  std::uint32_t m_newestClientTickTaken = 0;
  std::uint32_t m_lastClientTickApplied = 0;
  std::vector<std::byte> m_bytes; // kept between sends so that a tick allocates nothing once it has grown
};

} // namespace Game
