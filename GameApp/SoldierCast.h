#pragma once

#include "CombatEvent.h"
#include "Protocol.h"
#include "SoldierAnimator.h"
#include "SoldierRig.h"

#include <DirectXMath.h>

#include <span>
#include <vector>

namespace Game
{

// A soldier that died and is no longer in the server's picture is kept for this long, which is long enough to see it come apart.
inline constexpr float CORPSE_SECONDS = 4.0f;
static_assert(CORPSE_SECONDS > BODY_BREAKS_AFTER_SECONDS + BODY_BREAKS_FOR_SECONDS);

/// Every soldier on screen and what its body is doing (ADR-020). It is fed what the client already has:
/// the server's events once a step, and the soldiers to draw once a frame. It keeps one animator for
/// each soldier it is shown, starts their recoil, flinches and falls from the events, and forgets a
/// soldier that is no longer shown.
///
/// The rig is not owned, and has to outlive the cast.
class SoldierCast
{
public:
  struct Member
  {
    SoldierId id = 0;
    SoldierAnimator animator;
    SoldierStance stance;
    DirectX::XMFLOAT4X4 modelToWorld;
    float unseenSeconds = 0.0f;
    bool seen = false;
  };

  explicit SoldierCast(const SoldierRig& _rig) noexcept
    : m_rig(&_rig)
  {
  }

  /// Start what the events call for: recoil for who fired, a flinch for who was hit, a fall for who was
  /// killed, away from the shot. Call it once for each step of the client, before `Advance`. An event
  /// about a soldier that was never shown is dropped.
  void Play(std::span<const CombatEvent> _events);

  /// Move every body on by a frame. `_soldiers` is everyone to draw, the player's own soldier among them
  /// if it is to be drawn. A soldier whose plating is gone falls, with or without an event, and one whose
  /// plating is back stands up where it is shown.
  void Advance(float _deltaSeconds, std::span<const SoldierView> _soldiers);

  [[nodiscard]] std::span<const Member> Members() const noexcept
  {
    return m_members;
  }
  /// The member for a soldier, or null when it is not shown.
  [[nodiscard]] const Member* Find(SoldierId _id) const noexcept;

private:
  [[nodiscard]] Member* FindMember(SoldierId _id) noexcept;

  const SoldierRig* m_rig;
  std::vector<Member> m_members;
};

} // namespace Game
