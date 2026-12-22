#include "pch.h"

#include "GameServer.h"

#include "Tuning.h"

#include <algorithm>
#include <utility>

namespace Game
{

GameServer::GameServer(Arena _arena, const WaveTuning& _waves)
  : m_simulation(std::move(_arena)),
    m_waveTuning(_waves)
{
}

void GameServer::Step()
{
  if (m_client == nullptr || !m_client->IsOpen())
  {
    return;
  }
  TakeMessages();
  if (!m_waves.has_value())
  {
    return;
  }

  WaveDirector& waves = *m_waves;

  m_simulation.Command(m_player, NextCommand());
  waves.Step(m_simulation);
  m_simulation.Step();

  SendSnapshot();
  SendEvents();
}

void GameServer::TakeMessages()
{
  Neuron::Message message;
  while (m_client->Receive(message))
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
        TakeHello(hello);
      }
    }
    else if (kind == MessageKind::Input)
    {
      InputMessage input;
      if (Decode(message.bytes, input))
      {
        TakeInput(input);
      }
    }
  }
}

void GameServer::TakeHello(const HelloMessage& _hello)
{
  if (m_waves.has_value() || _hello.version != PROTOCOL_VERSION)
  {
    return;
  }
  const Heightfield& ground = m_simulation.World().Ground();
  m_player =
    m_simulation.Spawn((ground.MinXMeters() + ground.MaxXMeters()) * 0.5f, (ground.MinZMeters() + ground.MaxZMeters()) * 0.5f, 0.0f);
  m_waves.emplace(m_player, m_waveTuning);

  Encode(WelcomeMessage{.soldier = m_player, .serverTick = m_simulation.Tick()}, m_bytes);
  m_client->Send(Neuron::Delivery::Reliable, m_bytes);
}

void GameServer::TakeInput(const InputMessage& _input)
{
  if (!m_waves.has_value())
  {
    return;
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
    if (clientTick <= m_newestClientTickTaken)
    {
      continue;
    }
    m_newestClientTickTaken = clientTick;
    m_waiting.push_back({.clientTick = clientTick, .frame = _input.frames[index]});
  }
  while (m_waiting.size() > MAX_WAITING_INPUTS)
  {
    m_waiting.pop_front();
  }
}

SoldierCommand GameServer::NextCommand()
{
  // With nothing new from the client, the soldier keeps doing what it was last told. The client finds out
  // from the next snapshot that its own tick was not the one played, and corrects itself.
  if (!m_waiting.empty())
  {
    m_lastFrame = m_waiting.front().frame;
    m_lastClientTickApplied = m_waiting.front().clientTick;
    m_waiting.pop_front();
  }

  // The shot of this command is fired in the step about to be taken. What the client saw is older than
  // that by the trip of the snapshot to it, the wait before it was drawn, and the trip of the input back.
  const std::uint32_t firingTick = m_simulation.Tick() + 1;
  float seenTicksAgo = 0.0f;
  if (m_lastFrame.viewTick < firingTick)
  {
    seenTicksAgo = static_cast<float>(std::min(firingTick - m_lastFrame.viewTick, MAX_REWIND_TICKS + 1)) - m_lastFrame.viewFraction;
  }
  return {.move = m_lastFrame.move,
          .weapon = m_lastFrame.weapon,
          .seenTicksAgo = std::clamp(seenTicksAgo, 0.0f, static_cast<float>(MAX_REWIND_TICKS)),
          .aimYawOffsetRadians = m_lastFrame.aimYawOffsetRadians,
          .aimPitchOffsetRadians = m_lastFrame.aimPitchOffsetRadians};
}

void GameServer::SendSnapshot()
{
  SnapshotMessage snapshot;
  snapshot.serverTick = m_simulation.Tick();
  snapshot.lastClientTickApplied = m_lastClientTickApplied;
  snapshot.ownId = m_player;
  if (m_waves.has_value())
  {
    // The counts are held to what their fields carry; a fight that long has other problems.
    const WaveDirector& waves = *m_waves;
    snapshot.wave = static_cast<std::uint16_t>(std::min(waves.Wave(), 0xFFFFU));
    snapshot.standing = static_cast<std::uint8_t>(std::min(waves.Standing(), 0xFFU));
    snapshot.playerDeaths = static_cast<std::uint16_t>(std::min(waves.PlayerDeaths(), 0xFFFFU));
  }
  for (const Soldier& soldier : m_simulation.Soldiers())
  {
    if (soldier.id == m_player)
    {
      snapshot.ownMotion = soldier.motion;
      snapshot.ownVitals = soldier.vitals;
    }
    else if (snapshot.others.size() < MAX_SNAPSHOT_SOLDIERS)
    {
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
  }
  Encode(snapshot, m_bytes);
  m_client->Send(Neuron::Delivery::Datagram, m_bytes);
}

void GameServer::SendEvents()
{
  const std::vector<CombatEvent>& events = m_simulation.Events();
  for (std::size_t first = 0; first < events.size(); first += MAX_EVENTS_PER_MESSAGE)
  {
    const std::size_t count = std::min(MAX_EVENTS_PER_MESSAGE, events.size() - first);
    EventsMessage message;
    message.serverTick = m_simulation.Tick();
    message.events.assign(events.begin() + static_cast<std::ptrdiff_t>(first), events.begin() + static_cast<std::ptrdiff_t>(first + count));
    Encode(message, m_bytes);
    m_client->Send(Neuron::Delivery::Reliable, m_bytes);
  }
}

} // namespace Game
