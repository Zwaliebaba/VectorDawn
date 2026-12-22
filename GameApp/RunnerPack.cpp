#include "pch.h"

#include "RunnerPack.h"

#include "BodyKind.h"
#include "RunnerLook.h"
#include "SoldierCast.h"

#include <algorithm>
#include <cmath>

namespace Game
{

namespace
{

// The flicker has no beat this long, so the clock may start over here without a float running out of steps.
constexpr float CLOCK_WRAPS_SECONDS = 600.0f;

} // namespace

void RunnerPack::Play(std::span<const CombatEvent> _events)
{
  for (const CombatEvent& event : _events)
  {
    switch (event.kind)
    {
    case CombatEventKind::Hit:
      if (Member* const target = FindMember(event.target); target != nullptr)
      {
        target->animator.Hit();
      }
      break;
    case CombatEventKind::Killed:
      if (Member* const target = FindMember(event.target); target != nullptr)
      {
        target->animator.Kill();
      }
      break;
    case CombatEventKind::Fired: // the blow is drawn from how far the server says it is wound up
    case CombatEventKind::ShieldBroke:
      break;
    }
  }
}

void RunnerPack::Advance(float _deltaSeconds, std::span<const SoldierView> _runners)
{
  const float deltaSeconds = std::isfinite(_deltaSeconds) ? std::max(_deltaSeconds, 0.0f) : 0.0f;
  m_seconds = std::fmod(m_seconds + deltaSeconds, CLOCK_WRAPS_SECONDS);
  for (Member& member : m_members)
  {
    member.seen = false;
  }

  for (const SoldierView& view : _runners)
  {
    if (view.kind != BodyKind::Runner)
    {
      continue;
    }
    Member* member = FindMember(view.id);
    if (member == nullptr)
    {
      member = &m_members.emplace_back(Member{.id = view.id, .animator = RunnerAnimator(*m_rig), .modelToWorld = Neuron::IDENTITY_MATRIX});
    }
    else if (member->seen)
    {
      continue; // shown twice in one frame: the first one stands
    }
    member->seen = true;
    member->unseenSeconds = 0.0f;

    const bool alive = view.platingPoints > 0.0f;
    if (alive && member->animator.IsDead())
    {
      member->animator.Revive();
    }
    else if (!alive && !member->animator.IsDead())
    {
      member->animator.Kill();
    }
    if (alive)
    {
      member->stance = {.feet = view.feet, .yawRadians = view.yawRadians, .windUp = view.windUp};
      DirectX::XMStoreFloat4x4(&member->modelToWorld, RunnerWorld(DirectX::XMLoadFloat3(&view.feet), view.yawRadians));
    }
    // What has fallen lies where it fell, whatever the server does with the body afterwards, and its lights are out.
    member->glow = alive ? RunnerGlow(view.id, m_seconds, view.windUp) : 0.0f;
    member->animator.Update(deltaSeconds, member->stance);
  }

  // A runner alive that is no longer shown is gone at once. A fallen one goes on falling where it was, and lies there a while.
  for (Member& member : m_members)
  {
    if (!member.seen)
    {
      member.unseenSeconds += deltaSeconds;
      member.glow = 0.0f;
      if (member.animator.IsDead())
      {
        member.animator.Update(deltaSeconds, member.stance);
      }
    }
  }
  std::erase_if(m_members, [](const Member& _member)
                { return !_member.seen && (!_member.animator.IsDead() || !(_member.unseenSeconds < CORPSE_SECONDS)); });
}

const RunnerPack::Member* RunnerPack::Find(SoldierId _id) const noexcept
{
  const auto found = std::ranges::find(m_members, _id, &Member::id);
  return found == m_members.end() ? nullptr : &*found;
}

RunnerPack::Member* RunnerPack::FindMember(SoldierId _id) noexcept
{
  const auto found = std::ranges::find(m_members, _id, &Member::id);
  return found == m_members.end() ? nullptr : &*found;
}

} // namespace Game
