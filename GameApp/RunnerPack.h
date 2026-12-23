#pragma once

#include "CombatEvent.h"
#include "Protocol.h"
#include "RunnerAnimator.h"
#include "RunnerRig.h"

#include <DirectXMath.h>

#include <span>
#include <vector>

namespace Game
{

/// Every runner on screen and what its body is doing (ADR-036), as `SoldierCast` is for soldiers. It is
/// fed what the client already has: the server's events once a step, and the runners to draw once a
/// frame. A runner that was killed comes down where the server lets it fall, lies there for as long as
/// the server shows it, and `CORPSE_SECONDS` longer.
///
/// The rig is not owned, and has to outlive the pack.
class RunnerPack
{
public:
  struct Member
  {
    SoldierId id = 0;
    RunnerAnimator animator;
    RunnerStance stance;
    DirectX::XMFLOAT4X4 modelToWorld;
    float glow = 0.0f; // how brightly its lights burn, from 0 to 1
    float unseenSeconds = 0.0f;
    bool seen = false;
  };

  explicit RunnerPack(const RunnerRig& _rig) noexcept
    : m_rig(&_rig)
  {
  }

  /// Start what the events call for: a flinch for a runner that was hit, a fall for one that was killed.
  /// Call it once for each step of the client, before `Advance`. An event about anyone the pack was
  /// never shown, a soldier first of all, is dropped.
  void Play(std::span<const CombatEvent> _events);

  /// Move every body on by a frame. `_runners` is every runner to draw; a view of any other kind is
  /// passed over. A runner whose plating is gone falls, with or without an event, and one whose plating
  /// is back stands up where it is shown.
  void Advance(float _deltaSeconds, std::span<const SoldierView> _runners);

  [[nodiscard]] std::span<const Member> Members() const noexcept
  {
    return m_members;
  }
  /// The member for a runner, or null when it is not shown.
  [[nodiscard]] const Member* Find(SoldierId _id) const noexcept;

private:
  [[nodiscard]] Member* FindMember(SoldierId _id) noexcept;

  const RunnerRig* m_rig;
  std::vector<Member> m_members;
  float m_seconds = 0.0f; // the clock the lights flicker by
};

} // namespace Game
