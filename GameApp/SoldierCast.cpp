#include "pch.h"

#include "SoldierCast.h"

#include <algorithm>

namespace Game
{

void SoldierCast::Play(std::span<const CombatEvent> _events)
{
  for (const CombatEvent& event : _events)
  {
    switch (event.kind)
    {
    case CombatEventKind::Fired:
      if (Member* const source = FindMember(event.source); source != nullptr)
      {
        source->animator.Fire();
      }
      break;
    case CombatEventKind::Hit:
      if (Member* const target = FindMember(event.target); target != nullptr)
      {
        target->animator.Hit();
        target->animator.Jolt(DirectX::XMLoadFloat3(&event.position), DirectX::XMLoadFloat3(&event.direction), HIT_JOLT);
      }
      break;
    case CombatEventKind::Killed:
      if (Member* const target = FindMember(event.target); target != nullptr)
      {
        target->animator.Kill(DirectX::XMLoadFloat3(&event.direction));
      }
      break;
    case CombatEventKind::ShieldBroke:
      // It comes with the hit that broke it, and adds to that hit's jolt.
      if (Member* const target = FindMember(event.target); target != nullptr)
      {
        target->animator.Jolt(DirectX::XMLoadFloat3(&event.position), DirectX::XMLoadFloat3(&event.direction), SHIELD_BREAK_JOLT);
      }
      break;
    }
  }
}

void SoldierCast::Advance(float _deltaSeconds, std::span<const SoldierView> _soldiers)
{
  for (Member& member : m_members)
  {
    member.seen = false;
  }

  for (const SoldierView& view : _soldiers)
  {
    Member* member = FindMember(view.id);
    if (member == nullptr)
    {
      member = &m_members.emplace_back(Member{.id = view.id, .animator = SoldierAnimator(*m_rig), .modelToWorld = Neuron::IDENTITY_MATRIX});
      if (!(view.platingPoints > 0.0f))
      {
        member->animator.FellLongAgo();
      }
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
      member->animator.Kill(DirectX::XMVectorZero());
    }
    member->stance = {.feet = view.feet, .yawRadians = view.yawRadians, .pitchRadians = view.pitchRadians};
    DirectX::XMStoreFloat4x4(&member->modelToWorld, SoldierWorld(DirectX::XMLoadFloat3(&view.feet), view.yawRadians));
    member->animator.Update(_deltaSeconds, member->stance);
  }

  // Someone alive who is no longer shown is gone at once. Someone dead goes on falling where it was, and lies there a while.
  for (Member& member : m_members)
  {
    if (!member.seen)
    {
      member.unseenSeconds += std::max(_deltaSeconds, 0.0f);
      if (member.animator.IsDead())
      {
        member.animator.Update(_deltaSeconds, member.stance);
      }
    }
  }
  std::erase_if(m_members, [](const Member& _member)
                { return !_member.seen && (!_member.animator.IsDead() || !(_member.unseenSeconds < CORPSE_SECONDS)); });
}

const SoldierCast::Member* SoldierCast::Find(SoldierId _id) const noexcept
{
  const auto found = std::ranges::find(m_members, _id, &Member::id);
  return found == m_members.end() ? nullptr : &*found;
}

SoldierCast::Member* SoldierCast::FindMember(SoldierId _id) noexcept
{
  const auto found = std::ranges::find(m_members, _id, &Member::id);
  return found == m_members.end() ? nullptr : &*found;
}

} // namespace Game
