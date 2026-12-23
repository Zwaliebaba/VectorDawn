#include "pch.h"

#include "GameServer.h"

#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace DirectX;

namespace Game
{

GameServer::GameServer(Arena _arena, const WaveTuning& _waves, std::filesystem::path _save)
  : m_simulation(std::move(_arena)),
    m_waveTuning(_waves),
    m_savePath(std::move(_save))
{
  if (!m_savePath.empty())
  {
    m_save = ReadSave(m_savePath);
  }
  const Arena& world = m_simulation.World();
  if (world.Hub().has_value() && !world.Sites().empty())
  {
    m_waysReady.emplace(world);
  }
}

bool GameServer::Attach(std::unique_ptr<Neuron::Transport> _client)
{
  if (_client == nullptr || m_sessions.size() >= MAX_SESSIONS)
  {
    return false;
  }
  m_sessions.push_back(std::make_unique<Session>());
  m_sessions.back()->link = std::move(_client);
  return true;
}

void GameServer::SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept
{
  m_waveTuning.soldier = _tuning;
  for (const std::unique_ptr<Session>& held : m_sessions)
  {
    Session& session = *held;
    if (session.waves.has_value())
    {
      session.waves->SetSoldierTuning(_tuning);
    }
    if (session.orders.has_value())
    {
      session.orders->SetSoldierTuning(_tuning);
    }
  }
}

void GameServer::SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept
{
  m_waveTuning.runner = _tuning;
  for (const std::unique_ptr<Session>& held : m_sessions)
  {
    Session& session = *held;
    if (session.waves.has_value())
    {
      session.waves->SetRunnerTuning(_tuning);
    }
    if (session.orders.has_value())
    {
      session.orders->SetRunnerTuning(_tuning);
    }
  }
}

std::size_t GameServer::Players() const noexcept
{
  return static_cast<std::size_t>(
    std::ranges::count_if(m_sessions, [](const std::unique_ptr<Session>& _session) { return _session->player != 0; }));
}

void GameServer::Step()
{
  LetGoOfTheClosed();
  for (const std::unique_ptr<Session>& held : m_sessions)
  {
    Session& session = *held;
    TakeMessages(session);
  }
  if (Players() == 0)
  {
    return;
  }

  for (const std::unique_ptr<Session>& held : m_sessions)
  {
    Session& session = *held;
    if (session.player != 0)
    {
      StepFightOf(session);
    }
  }
  m_simulation.Step();

  // Where everybody stands now, sorted once, and from it whom each client is told of.
  const std::vector<Soldier>& bodies = m_simulation.Soldiers();
  m_grid.Clear();
  for (std::size_t index = 0; index < bodies.size(); ++index)
  {
    m_grid.Add(static_cast<std::uint32_t>(index), bodies[index].motion.feet.x, bodies[index].motion.feet.z);
  }
  m_grid.Close();
  for (const std::unique_ptr<Session>& held : m_sessions)
  {
    Session& session = *held;
    if (session.player != 0)
    {
      session.interest.Update(m_grid, bodies, m_simulation.Find(session.player));
      SendSnapshot(session);
      SendEvents(session);
      SendBoard(session);
    }
  }
}

void GameServer::LetGoOfTheClosed()
{
  for (std::size_t index = m_sessions.size(); index-- > 0;)
  {
    const Session& session = *m_sessions[index];
    if (session.link->IsOpen())
    {
      continue;
    }
    // A player that has gone takes its body along, and with it everyone who was there to fight it.
    std::vector<SoldierId> leaving{session.player};
    if (session.waves.has_value())
    {
      const WaveDirector& waves = *session.waves;
      leaving.insert(leaving.end(), waves.Soldiers().begin(), waves.Soldiers().end());
      leaving.insert(leaving.end(), waves.Runners().begin(), waves.Runners().end());
    }
    if (session.orders.has_value())
    {
      const std::vector<SoldierId> garrison = session.orders->Bodies();
      leaving.insert(leaving.end(), garrison.begin(), garrison.end());
    }
    for (const SoldierId body : leaving)
    {
      m_simulation.Remove(body);
    }
    m_sessions.erase(m_sessions.begin() + static_cast<std::ptrdiff_t>(index));
  }
}

void GameServer::StepFightOf(Session& _session)
{
  m_simulation.Command(_session.player, NextCommand(_session));
  if (_session.orders.has_value())
  {
    _session.orders->Step(m_simulation);
    // Money and modules are kept the moment they are had, so that a run that ends badly loses none.
    if (_session.keepsSave && (_session.orders->Money() != m_save.money || _session.orders->Modules() != m_save.modules))
    {
      m_save.money = _session.orders->Money();
      m_save.modules = _session.orders->Modules();
      if (!m_savePath.empty())
      {
        (void)WriteSave(m_savePath, m_save);
      }
    }
  }
  else if (_session.waves.has_value())
  {
    _session.waves->Step(m_simulation);
  }
}

void GameServer::TakeMessages(Session& _session)
{
  Neuron::Message message;
  while (_session.link->Receive(message))
  {
    MessageKind kind = MessageKind::Hello;
    if (!PeekKind(message.bytes, kind))
    {
      continue;
    }
    // A message that does not decode, or that only a server sends, is dropped and the client is not told.
    if (kind == MessageKind::Hello)
    {
      HelloMessage hello;
      if (Decode(message.bytes, hello))
      {
        TakeHello(_session, hello);
      }
    }
    else if (kind == MessageKind::Input)
    {
      InputMessage input;
      if (Decode(message.bytes, input))
      {
        TakeInput(_session, input);
      }
    }
    else if (kind == MessageKind::TakeOrder)
    {
      TakeOrderMessage order;
      // Whether the order is given shows on the board that is sent back, or does not.
      if (Decode(message.bytes, order) && _session.orders.has_value())
      {
        (void)_session.orders->Take(order.offer, order.seen, m_simulation);
      }
    }
    else if (kind == MessageKind::BuyModule)
    {
      BuyModuleMessage buy;
      // Likewise: the board that is sent back shows the module owned and the money gone, or neither.
      if (Decode(message.bytes, buy) && _session.orders.has_value())
      {
        (void)_session.orders->Buy(buy.module, m_simulation);
      }
    }
  }
}

XMFLOAT3 GameServer::FreeSpotAtStart() const noexcept
{
  // Players do not give way to each other (ADR-035), so two that arrive on one spot would stand in each
  // other for good. The first stands on the start itself, and the next ones around it, as seeds lie in a
  // sunflower: each a little further out and most of a turn on.
  constexpr float ROOM_METERS = 1.5f;
  constexpr float TURN_RADIANS = 2.39996323f;
  constexpr std::size_t MOST_TRIES = 4 * MAX_SESSIONS;
  const Arena::StartDesc& start = m_simulation.World().Start();
  XMFLOAT3 spot{start.xMeters, 0.0f, start.zMeters};
  for (std::size_t attempt = 0; attempt < MOST_TRIES; ++attempt)
  {
    const float outMeters = ROOM_METERS * std::sqrt(static_cast<float>(attempt));
    const float turnRadians = TURN_RADIANS * static_cast<float>(attempt);
    spot = {start.xMeters + outMeters * std::sin(turnRadians), 0.0f, start.zMeters + outMeters * std::cos(turnRadians)};
    const bool taken =
      std::ranges::any_of(m_sessions,
                          [this, &spot](const std::unique_ptr<Session>& _session)
                          {
                            const Soldier* body = m_simulation.Find(_session->player);
                            return body != nullptr && std::hypot(body->motion.feet.x - spot.x, body->motion.feet.z - spot.z) < ROOM_METERS;
                          });
    if (!taken)
    {
      break;
    }
  }
  return spot;
}

void GameServer::TakeHello(Session& _session, const HelloMessage& _hello)
{
  if (_session.player != 0 || _hello.version != PROTOCOL_VERSION)
  {
    return;
  }
  const Arena& world = m_simulation.World();
  const XMFLOAT3 spot = FreeSpotAtStart();
  _session.player = m_simulation.Spawn(spot.x, spot.z, 0.0f);
  if (_session.player == 0)
  {
    return;
  }
  // Where there is a hub to take orders at and sites to send the player to, the fight is about orders,
  // and nobody comes for a player who has taken none. Anywhere else the waves come.
  if (world.Hub().has_value() && !world.Sites().empty())
  {
    OrderTuning orders;
    orders.soldier = m_waveTuning.soldier;
    orders.runner = m_waveTuning.runner;
    _session.orders.emplace(_session.player, world, orders);
    // The file is the first player's, for as long as the server runs: a later one does not come into its money.
    if (!m_saveTaken)
    {
      m_saveTaken = true;
      _session.keepsSave = true;
      _session.orders->SetMoney(m_save.money);
      _session.orders->SetModules(m_save.modules, m_simulation);
    }
    if (m_waysReady.has_value())
    {
      _session.orders->GiveWays(WayField(*m_waysReady));
    }
  }
  else
  {
    _session.waves.emplace(_session.player, m_waveTuning);
  }

  Encode(WelcomeMessage{.soldier = _session.player, .serverTick = m_simulation.Tick()}, m_bytes);
  _session.link->Send(Neuron::Delivery::Reliable, m_bytes);
}

void GameServer::TakeInput(Session& _session, const InputMessage& _input) const
{
  if (_session.player == 0)
  {
    return;
  }
  // Which snapshot the client holds: the next one is written as what changed since. A client cannot
  // hold one that has not been sent, and a datagram that was overtaken does not take the answer back.
  if (_input.lastServerTickSeen <= m_simulation.Tick())
  {
    _session.newestServerTickSeen = std::max(_session.newestServerTickSeen, _input.lastServerTickSeen);
  }
  // `frames[0]` is the newest tick, so walk from the back to take them in the order they were played.
  for (std::size_t index = _input.frames.size(); index-- > 0;)
  {
    if (_input.clientTick < index)
    {
      continue;
    }
    const auto clientTick = _input.clientTick - static_cast<std::uint32_t>(index);
    // A tick that came before, in an earlier datagram or one that overtook this one, is not played twice.
    if (clientTick <= _session.newestClientTickTaken)
    {
      continue;
    }
    _session.newestClientTickTaken = clientTick;
    _session.waiting.push_back({.clientTick = clientTick, .frame = _input.frames[index]});
  }
  while (_session.waiting.size() > MAX_WAITING_INPUTS)
  {
    _session.waiting.pop_front();
  }
}

SoldierCommand GameServer::NextCommand(Session& _session) const
{
  // With nothing new from the client, the soldier keeps doing what it was last told. The client finds out
  // from the next snapshot that its own tick was not the one played, and corrects itself.
  if (!_session.waiting.empty())
  {
    _session.lastFrame = _session.waiting.front().frame;
    _session.lastClientTickApplied = _session.waiting.front().clientTick;
    _session.waiting.pop_front();
  }

  // The shot of this command is fired in the step about to be taken. What the client saw is older than
  // that by the trip of the snapshot to it, the wait before it was drawn, and the trip of the input back.
  const InputFrame& frame = _session.lastFrame;
  const std::uint32_t firingTick = m_simulation.Tick() + 1;
  float seenTicksAgo = 0.0f;
  if (frame.viewTick < firingTick)
  {
    seenTicksAgo = static_cast<float>(std::min(firingTick - frame.viewTick, MAX_REWIND_TICKS + 1)) - frame.viewFraction;
  }
  return {.move = frame.move,
          .weapon = frame.weapon,
          .seenTicksAgo = std::clamp(seenTicksAgo, 0.0f, static_cast<float>(MAX_REWIND_TICKS)),
          .aimYawOffsetRadians = frame.aimYawOffsetRadians,
          .aimPitchOffsetRadians = frame.aimPitchOffsetRadians};
}

void GameServer::SendSnapshot(Session& _session)
{
  SnapshotMessage snapshot;
  snapshot.serverTick = m_simulation.Tick();
  snapshot.lastClientTickApplied = _session.lastClientTickApplied;
  snapshot.ownId = _session.player;
  if (_session.waves.has_value())
  {
    // The counts are held to what their fields carry; a fight that long has other problems.
    const WaveDirector& waves = *_session.waves;
    snapshot.wave = static_cast<std::uint16_t>(std::min(waves.Wave(), 0xFFFFU));
    snapshot.standing = static_cast<std::uint8_t>(std::min(waves.Standing(), 0xFFU));
    snapshot.playerDeaths = static_cast<std::uint16_t>(std::min(waves.PlayerDeaths(), 0xFFFFU));
  }
  else if (_session.orders.has_value())
  {
    // There are no waves to count. Those still standing are the garrison of the order that is out.
    snapshot.standing = static_cast<std::uint8_t>(std::min(_session.orders->Standing(), 0xFFU));
    snapshot.playerDeaths = static_cast<std::uint16_t>(std::min(_session.orders->PlayerDeaths(), 0xFFFFU));
  }
  if (const Soldier* own = m_simulation.Find(_session.player))
  {
    snapshot.ownMotion = own->motion;
    snapshot.ownVitals = own->vitals;
  }
  // The nearest come first: when there are more than a client is told of at once, it is the far ones that are left out.
  const std::vector<Soldier>& bodies = m_simulation.Soldiers();
  for (const Interest::Held& held : _session.interest.Bodies())
  {
    if (snapshot.others.size() == MAX_SNAPSHOT_BODIES)
    {
      break;
    }
    const Soldier& soldier = bodies[held.index];
    snapshot.others.push_back({.id = soldier.id,
                               .feet = soldier.motion.feet,
                               .yawRadians = soldier.command.move.yawRadians,
                               .pitchRadians = soldier.command.move.pitchRadians,
                               .shieldPoints = soldier.vitals.shieldPoints,
                               .platingPoints = soldier.vitals.platingPoints,
                               .weapon = soldier.command.weapon,
                               .dashing = soldier.motion.dashTicksLeft > 0,
                               .kind = soldier.kind,
                               .windUp = IsAlive(soldier.vitals) ? soldier.command.windUp : 0.0f});
  }
  _session.snapshots.Encode(snapshot, _session.newestServerTickSeen, m_bytes);
  _session.link->Send(Neuron::Delivery::Datagram, m_bytes);
}

void GameServer::SendEvents(const Session& _session)
{
  // A client is told what happened where it is told of bodies, and whatever happened to its own.
  EventsMessage message;
  message.serverTick = m_simulation.Tick();
  const auto send = [this, &_session, &message]
  {
    Encode(message, m_bytes);
    _session.link->Send(Neuron::Delivery::Reliable, m_bytes);
    message.events.clear();
  };
  for (const CombatEvent& event : m_simulation.Events())
  {
    if (!_session.interest.Hears(event))
    {
      continue;
    }
    message.events.push_back(event);
    if (message.events.size() == MAX_EVENTS_PER_MESSAGE)
    {
      send();
    }
  }
  if (!message.events.empty())
  {
    send();
  }
}

void GameServer::SendBoard(Session& _session)
{
  // The board goes out when it has changed, and once to a client that has just come.
  if (!_session.orders.has_value() || _session.orders->Revision() == _session.boardRevisionSent)
  {
    return;
  }
  _session.boardRevisionSent = _session.orders->Revision();
  Encode(BoardMessage{.board = _session.orders->Board()}, m_bytes);
  _session.link->Send(Neuron::Delivery::Reliable, m_bytes);
}

} // namespace Game
