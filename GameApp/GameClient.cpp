#include "pch.h"

#include "GameClient.h"

#include "SoldierShape.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

// A prediction that is off by less than this is the same prediction: a millimeter, or a millimeter a second.
constexpr float SAME_PREDICTION = 1.0e-3f;

[[nodiscard]] bool IsNear(const XMFLOAT3& _a, const XMFLOAT3& _b) noexcept
{
  const XMVECTOR apart = XMVectorSubtract(XMLoadFloat3(&_a), XMLoadFloat3(&_b));
  return XMVectorGetX(XMVector3Length(apart)) < SAME_PREDICTION;
}

// From one yaw part of the way to another, the short way round.
[[nodiscard]] float BlendYaw(float _fromRadians, float _toRadians, float _part) noexcept
{
  float turnRadians = std::fmod(_toRadians - _fromRadians, XM_2PI);
  if (turnRadians > XM_PI)
  {
    turnRadians -= XM_2PI;
  }
  else if (turnRadians < -XM_PI)
  {
    turnRadians += XM_2PI;
  }
  return _fromRadians + turnRadians * _part;
}

} // namespace

GameClient::GameClient(Arena _arena)
  : m_arena(std::move(_arena))
{
}

void GameClient::Step(const PlayerInput& _input)
{
  m_events.clear();
  m_firedAhead = false;
  if (m_server == nullptr || !m_server->IsOpen())
  {
    return;
  }
  if (!m_saidHello)
  {
    Encode(HelloMessage{.world = m_arena.Hash()}, m_bytes);
    m_server->Send(Neuron::Delivery::Reliable, m_bytes);
    m_saidHello = true;
  }
  TakeMessages();
  while (!m_shotsAhead.empty() && m_shotsAhead.front() + SHOT_CONFIRM_TICKS < m_lastTickApplied)
  {
    m_shotsAhead.pop_front(); // the server never fired it: the soldier fell first
  }
  if (!IsPlaying())
  {
    return;
  }
  AdvanceView();

  ++m_clientTick;
  const double viewTick = std::floor(m_viewTicks);
  // The input as the server will read it, so that the step taken here is the step it takes.
  const InputFrame frame{.move = Quantized(_input.move),
                         .weapon = _input.weapon,
                         .viewTick = static_cast<std::uint32_t>(viewTick),
                         .viewFraction = static_cast<float>(m_viewTicks - viewTick),
                         .aimYawOffsetRadians = _input.aimYawOffsetRadians,
                         .aimPitchOffsetRadians = _input.aimPitchOffsetRadians};

  m_feetBeforeStep = m_motion.feet;
  Predict(frame);
  PredictShot(frame);

  m_unconfirmed.push_back({.clientTick = m_clientTick, .frame = frame});
  if (m_unconfirmed.size() > MAX_UNCONFIRMED_INPUTS)
  {
    m_unconfirmed.pop_front();
  }
  m_recent.push_front(frame);
  if (m_recent.size() > MAX_INPUT_FRAMES)
  {
    m_recent.pop_back();
  }
  SendInput();
}

void GameClient::Predict(const InputFrame& _frame) noexcept
{
  // The dead do as they are told no more, and the server lets them fall.
  if (IsAlive(m_vitals))
  {
    StepMotion(m_motion, _frame.move, m_arena);
  }
  else
  {
    StepFallen(m_motion, GRAVITY_METERS_PER_SECOND_SQUARED, m_arena);
  }
}

void GameClient::PredictShot(const InputFrame& _frame)
{
  // As `Simulation::Step` counts the ticks between two shots, and as `Simulation::Fire` aims one.
  if (!IsAlive(m_vitals))
  {
    return;
  }
  if (m_ticksUntilShot > 0)
  {
    --m_ticksUntilShot;
  }
  if ((_frame.move.buttons & Button::FIRE) == 0 || m_ticksUntilShot > 0)
  {
    return;
  }
  m_ticksUntilShot = SpecOf(_frame.weapon).ticksBetweenShots;
  CombatEvent& fired =
    m_events.emplace_back(CombatEvent{.kind = CombatEventKind::Fired, .source = m_own, .target = m_own, .weapon = _frame.weapon});
  XMStoreFloat3(&fired.position, ShotOriginAt(XMLoadFloat3(&m_motion.feet)));
  XMStoreFloat3(&fired.direction,
                AimOf(_frame.move.yawRadians + _frame.aimYawOffsetRadians, _frame.move.pitchRadians + _frame.aimPitchOffsetRadians));
  m_shotsAhead.push_back(m_clientTick);
  m_firedAhead = true;
}

void GameClient::TakeEvents(const std::vector<CombatEvent>& _events)
{
  for (const CombatEvent& event : _events)
  {
    if (event.kind == CombatEventKind::Fired && event.source == m_own && !m_shotsAhead.empty())
    {
      // This shot was seen and heard when it was fired. One that was not foreseen is late, and better than never.
      m_shotsAhead.pop_front();
      continue;
    }
    m_events.push_back(event);
  }
}

void GameClient::TakeMessages()
{
  Neuron::Message message;
  while (m_server->Receive(message))
  {
    MessageKind kind = MessageKind::Hello;
    if (!PeekKind(message.bytes, kind))
    {
      continue;
    }
    if (kind == MessageKind::Snapshot)
    {
      SnapshotMessage snapshot;
      if (m_decoder.Decode(message.bytes, snapshot))
      {
        TakeSnapshot(snapshot);
      }
    }
    else if (kind == MessageKind::Events)
    {
      EventsMessage events;
      if (Decode(message.bytes, events))
      {
        TakeEvents(events.events);
      }
    }
    else if (kind == MessageKind::Board)
    {
      BoardMessage board;
      if (Decode(message.bytes, board))
      {
        m_board = board.board;
      }
    }
    else if (kind == MessageKind::Welcome)
    {
      WelcomeMessage welcome;
      if (Decode(message.bytes, welcome))
      {
        m_own = welcome.soldier;
      }
    }
    else if (kind == MessageKind::Refused)
    {
      RefusedMessage refused;
      if (Decode(message.bytes, refused))
      {
        m_refusal = refused.reason;
      }
    }
  }
}

void GameClient::TakeOrder(std::size_t _offer)
{
  if (m_server == nullptr || !m_server->IsOpen() || _offer >= m_board.offerCount)
  {
    return;
  }
  Encode(TakeOrderMessage{.offer = static_cast<std::uint8_t>(_offer), .seen = m_board.offers[_offer]}, m_bytes);
  m_server->Send(Neuron::Delivery::Reliable, m_bytes);
}

void GameClient::BuyModule(ModuleKind _module)
{
  if (m_server == nullptr || !m_server->IsOpen())
  {
    return;
  }
  Encode(BuyModuleMessage{.module = _module}, m_bytes);
  m_server->Send(Neuron::Delivery::Reliable, m_bytes);
}

void GameClient::PressOn()
{
  if (m_server == nullptr || !m_server->IsOpen() || !m_board.hasFurther)
  {
    return;
  }
  Encode(PressOnMessage{.seen = m_board.further}, m_bytes);
  m_server->Send(Neuron::Delivery::Reliable, m_bytes);
}

void GameClient::HandleCase(bool _lifts)
{
  if (m_server == nullptr || !m_server->IsOpen() || m_board.active.kind != OrderKind::Recover || m_board.stage != OrderStage::Out)
  {
    return;
  }
  Encode(HandleCaseMessage{.lifts = _lifts}, m_bytes);
  m_server->Send(Neuron::Delivery::Reliable, m_bytes);
}

void GameClient::TakeSnapshot(SnapshotMessage& _snapshot)
{
  // Datagrams overtake each other. One older than the newest held says nothing new.
  if (!m_snapshots.empty() && _snapshot.serverTick <= m_snapshots.back().serverTick)
  {
    return;
  }
  m_own = _snapshot.ownId;
  m_vitals = _snapshot.ownVitals;
  m_lastTickApplied = _snapshot.lastClientTickApplied;
  m_standing = {.soldiers = _snapshot.standing, .playerDeaths = _snapshot.playerDeaths};

  // Start again from what the server says is so, and play again every input it had not yet played.
  const MotionState predicted = m_motion;
  m_motion = _snapshot.ownMotion;
  while (!m_unconfirmed.empty() && m_unconfirmed.front().clientTick <= _snapshot.lastClientTickApplied)
  {
    m_unconfirmed.pop_front();
  }
  for (const PlayedInput& played : m_unconfirmed)
  {
    Predict(played.frame);
  }
  if (!m_snapshots.empty() && (!IsNear(predicted.feet, m_motion.feet) || !IsNear(predicted.velocity, m_motion.velocity)))
  {
    ++m_corrections;
  }

  m_snapshots.push_back({.serverTick = _snapshot.serverTick, .others = std::move(_snapshot.others)});
  if (m_snapshots.size() > MAX_KEPT_SNAPSHOTS)
  {
    m_snapshots.pop_front();
  }
}

void GameClient::AdvanceView() noexcept
{
  const double targetTicks = std::max(static_cast<double>(m_snapshots.back().serverTick) - VIEW_DELAY_TICKS, 0.0);
  if (!m_viewStarted)
  {
    m_viewTicks = targetTicks;
    m_viewStarted = true;
    return;
  }
  // The clock runs at the pace of the client's own ticks and is drawn toward where the snapshots say it
  // should be, so that it neither drifts from the server's clock nor jumps with every late datagram.
  m_viewTicks += 1.0;
  const double errorTicks = targetTicks - m_viewTicks;
  m_viewTicks = std::abs(errorTicks) > VIEW_SNAP_TICKS ? targetTicks : m_viewTicks + errorTicks * VIEW_PULL_PER_TICK;
}

void GameClient::SendInput()
{
  InputMessage message;
  message.clientTick = m_clientTick;
  message.lastServerTickSeen = m_snapshots.back().serverTick;
  message.frames.assign(m_recent.begin(), m_recent.end());
  Encode(message, m_bytes);
  m_server->Send(Neuron::Delivery::Datagram, m_bytes);
}

XMVECTOR XM_CALLCONV GameClient::OwnFeet(float _stepFraction) const noexcept
{
  return XMVectorLerp(XMLoadFloat3(&m_feetBeforeStep), XMLoadFloat3(&m_motion.feet), std::clamp(_stepFraction, 0.0f, 1.0f));
}

void GameClient::Others(float _stepFraction, std::vector<SoldierView>& _outSoldiers) const
{
  _outSoldiers.clear();
  if (m_snapshots.empty())
  {
    return;
  }
  const double viewTicks = m_viewTicks + static_cast<double>(std::clamp(_stepFraction, 0.0f, 1.0f));

  // The last snapshot at or before the moment drawn, and the one after it. Before the oldest or after the
  // newest there is only one, and the soldiers stand still there: guessing ahead is not done.
  std::size_t later = 0;
  while (later < m_snapshots.size() && static_cast<double>(m_snapshots[later].serverTick) <= viewTicks)
  {
    ++later;
  }
  const KeptSnapshot& from = m_snapshots[later > 0 ? later - 1 : 0];
  _outSoldiers = from.others;
  if (later == 0)
  {
    return;
  }

  // Who is drawn is who that snapshot holds. Where each is drawn comes from its own samples: a body that
  // is far off, or that did not fit, is not told of in every snapshot, and a snapshot then still holds
  // it as an earlier tick had it (ADR-059). So each is drawn between the last sample at or before the
  // moment drawn and the first one after it, wherever among the snapshots those two are.
  for (SoldierView& soldier : _outSoldiers)
  {
    const SoldierView* before = nullptr;
    const SoldierView* after = nullptr;
    for (const KeptSnapshot& kept : m_snapshots)
    {
      const auto found = std::ranges::lower_bound(kept.others, soldier.id, {}, &SoldierView::id);
      if (found == kept.others.end() || found->id != soldier.id)
      {
        continue;
      }
      if (static_cast<double>(found->sampleTick) <= viewTicks)
      {
        if (before == nullptr || found->sampleTick > before->sampleTick)
        {
          before = &*found;
        }
      }
      else if (after == nullptr || found->sampleTick < after->sampleTick)
      {
        after = &*found;
      }
    }
    if (before == nullptr)
    {
      continue;
    }
    // How hurt it is, and what it holds, is as the snapshot says. Where it stands is as its samples say.
    soldier.feet = before->feet;
    soldier.yawRadians = before->yawRadians;
    soldier.pitchRadians = before->pitchRadians;
    soldier.sampleTick = before->sampleTick;
    if (after == nullptr)
    {
      continue; // nothing later is known of it, and guessing ahead is not done
    }
    const auto part = static_cast<float>((viewTicks - static_cast<double>(before->sampleTick)) /
                                         static_cast<double>(after->sampleTick - before->sampleTick));
    XMStoreFloat3(&soldier.feet, XMVectorLerp(XMLoadFloat3(&before->feet), XMLoadFloat3(&after->feet), part));
    soldier.yawRadians = BlendYaw(before->yawRadians, after->yawRadians, part);
    soldier.pitchRadians = before->pitchRadians + (after->pitchRadians - before->pitchRadians) * part;
  }
}

} // namespace Game
