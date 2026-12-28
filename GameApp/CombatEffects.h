#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "CombatEvent.h"
#include "EffectVertex.h"
#include "PointLight.h"
#include "Protocol.h"
#include "SoldierCast.h"
#include "Weapon.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

// How the fight's lights look (ADR-025). Every number is a first guess, tuned by looking.

// A bolt is drawn this long, with a head this wide. It is far larger than the line the server tests,
// because it has to be seen coming from sixty meters.
inline constexpr float BOLT_LENGTH_METERS = 2.4f;
inline constexpr float BOLT_RADIUS_METERS = 0.09f;
inline constexpr float BOLT_CORE_LENGTH_METERS = 0.5f;
inline constexpr float BOLT_CORE_RADIUS_METERS = 0.15f;
// A bolt leaves from the muzzle as drawn and is on the line the server flies it along after this far.
inline constexpr float BOLT_JOIN_METERS = 8.0f;
// A bolt that starts behind where it should be drawn flies this much faster until it is there.
inline constexpr float BOLT_CATCH_UP_SCALE = 1.0f;
// The player's own bolt leaves at the click, before the server has fired it, and flies at this part of its
// speed until the events' clock has caught up with it. So past a few dozen meters it is seen to land when
// the server says what it hit.
inline constexpr float BOLT_HOLD_BACK_SCALE = 0.5f;
// No more of a head start than this is believed, whatever the caller measured.
inline constexpr float MAX_LEAD_SECONDS = 0.25f;
// A hit is the end of the bolt of its shooter that is nearest to it along its flight, within this far.
inline constexpr float BOLT_MATCH_METERS = 8.0f;

inline constexpr float TRACER_SECONDS = 0.07f;
inline constexpr float TRACER_HALF_WIDTH_METERS = 0.018f;
inline constexpr float FLASH_SECONDS = 0.06f;
inline constexpr float FLASH_LENGTH_METERS = 0.55f;
// With textures (ADR-027) the flame seen from the side is this long.
inline constexpr float FLASH_SIDE_LENGTH_METERS = 0.8f;
inline constexpr float SHIELD_IMPACT_SECONDS = 0.20f;
inline constexpr float SHIELD_IMPACT_RADIUS_METERS = 0.45f;
inline constexpr float PLATING_IMPACT_SECONDS = 0.24f;
inline constexpr float PLATING_SPARK_METERS = 0.7f;
inline constexpr float SHIELD_BREAK_SECONDS = 0.40f;
inline constexpr float SHIELD_BREAK_RADIUS_METERS = 1.1f;
inline constexpr float SURFACE_IMPACT_SECONDS = 0.16f;
inline constexpr float SURFACE_SPARK_METERS = 0.4f;

// A dash leaves a streak behind the soldier that fades over this long, at this height above its feet.
inline constexpr float DASH_STREAK_SECONDS = 0.30f;
inline constexpr float DASH_STREAK_HEIGHT_METERS = 1.0f;
inline constexpr float DASH_STREAK_HALF_WIDTH_METERS = 0.30f;
inline constexpr float DASH_FLARE_SECONDS = 0.22f;
inline constexpr float DASH_FLARE_RADIUS_METERS = 0.8f;
// Feet that move further than this between two frames were put somewhere else, and leave no streak.
inline constexpr float DASH_TELEPORT_METERS = 3.0f;

// What the fight throws on the ground and on whoever stands near (ADR-102): how far from itself, and how strongly
// beside it. The sun is about 1.5.
inline constexpr float BOLT_LIGHT_REACH_METERS = 4.5f;
inline constexpr float BOLT_LIGHT_STRENGTH = 1.8f;
inline constexpr float FLASH_LIGHT_REACH_METERS = 6.0f;
inline constexpr float FLASH_LIGHT_STRENGTH = 3.0f;
inline constexpr float IMPACT_LIGHT_REACH_METERS = 4.0f;
inline constexpr float IMPACT_LIGHT_STRENGTH = 3.0f;
inline constexpr float SHIELD_BREAK_LIGHT_REACH_METERS = 7.0f;
inline constexpr float SHIELD_BREAK_LIGHT_STRENGTH = 5.0f;
// Further from the eye than this what they throw is too small to be seen.
inline constexpr float FIGHT_LIGHT_SEEN_METERS = 90.0f;

// The most of each kind kept at once. One more than that takes the place of the oldest.
inline constexpr std::size_t MAX_BOLTS = 256;
inline constexpr std::size_t MAX_TRACERS = 64;
inline constexpr std::size_t MAX_FLASHES = 64;
inline constexpr std::size_t MAX_IMPACTS = 128;
inline constexpr std::size_t MAX_DASH_STREAKS = 256;

/// What a hit looks like, which is what it landed on.
enum class ImpactKind : std::uint8_t
{
  Shield,      // a ring that spreads over the shield
  Plating,     // sparks thrown back off the plating
  ShieldBreak, // the shield going: a wide ring and shards
  Surface      // a bolt ending on the ground or on cover
};

/// The lights of the fight (ADR-025): bolts in flight, slugs' tracers, muzzle flashes, impacts and the
/// streak of a dash. It is fed what the client already has, the server's events once a step and the
/// soldiers to draw once a frame, and makes triangles for the effect pipeline. It touches no Direct3D type.
///
/// A bolt in flight is not on the wire, so each one is flown here from the event that says it was fired:
/// along the same line, at the same speed, ending where the arena or its reach ends it, where a soldier
/// as drawn is in its way, or where the server says it hit.
///
/// The arena is not owned, and has to outlive the effects.
class CombatEffects
{
public:
  /// What the events of one step are played against.
  struct Scene
  {
    SoldierId own = 0; // the player's own soldier: its lights are the player's color, all others the enemy's
    // How far ahead of the server's fight the player's own soldier is played: the round trip. A bolt
    // somebody else fired is drawn that much further along, so that it is seen to reach the player when
    // the server will have it reach the player. Zero draws every bolt where the event's arrival puts it.
    float leadSeconds = 0.0f;
    // Where muzzles are. Null, or a shooter it does not hold, starts a shot's lights where the shot starts.
    const SoldierCast* cast = nullptr;
    // Whether the player's own shot is one the server has not told of yet (`GameClient::FiredAhead`).
    bool ownAhead = false;
    // Everyone else as drawn when that shot was fired: a slug fired ahead ends on them.
    std::span<const SoldierView> others;
  };

  struct Bolt
  {
    DirectX::XMFLOAT3 origin{};       // where the server's bolt started
    DirectX::XMFLOAT3 direction{};    // length one
    DirectX::XMFLOAT3 muzzleOffset{}; // from the origin to the muzzle it is drawn leaving
    float drawnMeters = 0.0f;         // how far along its line it is drawn
    float wireMeters = 0.0f;          // how far along it is by the clock the events arrive on
    float endMeters = 0.0f;           // where the arena or its reach ends it
    float leadSecondsLeft = 0.0f;     // the head start it has still to make up
    float aheadSecondsLeft = 0.0f;    // the head start it was fired with and has still to give up: the player's own
    std::uint32_t serial = 0;         // counts up with every bolt made, so that one is told from another while it flies
    SoldierId source = 0;
    bool hostile = false;
    bool endsOnSurface = false;
    bool meetsSoldiers = false; // while it is drawn ahead of the server's word it ends on a soldier as drawn
    bool spent = false;         // no longer drawn, and kept only until the server's word on it is past
  };

  struct Tracer
  {
    DirectX::XMFLOAT3 from{};     // the muzzle it is drawn leaving
    DirectX::XMFLOAT3 shotFrom{}; // where the server's shot started
    DirectX::XMFLOAT3 to{};
    float ageSeconds = 0.0f;
    SoldierId source = 0;
    bool hostile = false;
    bool endsOnSurface = false;
    bool fresh = true; // made by the events being played, so a hit among them may still shorten it
  };

  struct Flash
  {
    DirectX::XMFLOAT3 position{};
    DirectX::XMFLOAT3 direction{};
    float ageSeconds = 0.0f;
    float turnRadians = 0.0f; // so that two flashes do not show their tongues the same way round
    WeaponKind weapon = WeaponKind::PulseRifle;
    bool hostile = false;
  };

  struct Impact
  {
    DirectX::XMFLOAT3 position{};
    DirectX::XMFLOAT3 direction{}; // the way the shot was going
    float ageSeconds = 0.0f;
    float turnRadians = 0.0f; // so that two impacts do not throw their sparks the same way
    ImpactKind kind = ImpactKind::Plating;
    bool hostile = false;
  };

  struct DashStreak
  {
    DirectX::XMFLOAT3 from{};
    DirectX::XMFLOAT3 to{};
    float ageSeconds = 0.0f;
    bool hostile = false;
    bool flare = false; // the ring at the start of a dash, facing along it
  };

  explicit CombatEffects(const Arena& _arena) noexcept
    : m_arena(&_arena)
  {
  }

  /// Start what the events call for. Call it once for each step of the client, after the cast has been
  /// advanced to the frame before, so that muzzles are where they were drawn.
  void Play(std::span<const CombatEvent> _events, const Scene& _scene);

  /// Move every light on by a frame. `_soldiers` is everyone drawn, the player's own soldier `_own` among
  /// them: a bolt drawn ahead of the server ends on them, and the ones that dash leave a streak.
  void Advance(float _deltaSeconds, std::span<const SoldierView> _soldiers, SoldierId _own);

  /// The frame's triangles. Replaces `_outVertices`. Bolts come first, so that they are the last to be
  /// lost when there is more to draw than the pipeline takes.
  /// These are made without textures (ADR-025), for a pipeline that has none.
  void Build(std::vector<Neuron::EffectVertex>& _outVertices) const;

  /// The frame's triangles for a pipeline that holds the effect textures as its layers (ADR-027), seen
  /// from `_eyeMeters`: flashes, sparks and shield hits are sheets that show a texture, and a bolt and
  /// the start of a dash carry a glow turned to the eye. Bolts come first here too.
  void XM_CALLCONV Build(std::vector<Neuron::EffectVertex>& _outVertices, DirectX::FXMVECTOR _eyeMeters) const;

  /// What the bolts, the muzzle flashes and the hits throw on what is near them, seen from `_eyeMeters`: the nearest
  /// to the eye first, and no more than fit into `_outLights`. How many there are.
  [[nodiscard]] std::size_t XM_CALLCONV Lights(std::span<Neuron::PointLight> _outLights, DirectX::FXMVECTOR _eyeMeters) const;

  /// Where a bolt is drawn: on the server's line, or between the muzzle and it during the first stretch.
  [[nodiscard]] static DirectX::XMVECTOR XM_CALLCONV BoltHead(const Bolt& _bolt) noexcept;

  [[nodiscard]] const std::vector<Bolt>& Bolts() const noexcept
  {
    return m_bolts;
  }
  [[nodiscard]] const std::vector<Tracer>& Tracers() const noexcept
  {
    return m_tracers;
  }
  [[nodiscard]] const std::vector<Flash>& Flashes() const noexcept
  {
    return m_flashes;
  }
  [[nodiscard]] const std::vector<Impact>& Impacts() const noexcept
  {
    return m_impacts;
  }
  [[nodiscard]] const std::vector<DashStreak>& DashStreaks() const noexcept
  {
    return m_dashStreaks;
  }

private:
  // What is remembered of a soldier from one frame to the next.
  struct Seen
  {
    SoldierId id = 0;
    DirectX::XMFLOAT3 feet{};
    float shieldPoints = 0.0f;
    bool shieldDown = false; // the next hit lands on plating
    bool dashing = false;
    bool flared = false; // this dash has had its flare
    bool seen = false;
  };

  [[nodiscard]] Seen* FindSeen(SoldierId _id) noexcept;
  void PlayFired(const CombatEvent& _event, const Scene& _scene);
  void PlayHit(const CombatEvent& _event, const Scene& _scene);
  void EndBoltAt(const CombatEvent& _event) noexcept;
  void AddImpact(const Impact& _impact);
  void AdvanceBolts(float _deltaSeconds, std::span<const SoldierView> _soldiers);
  void FollowSoldiers(std::span<const SoldierView> _soldiers, SoldierId _own);
  // Null draws without textures.
  void AppendLights(std::vector<Neuron::EffectVertex>& _out, const DirectX::XMFLOAT3* _eyeMeters) const;

  const Arena* m_arena;
  std::vector<Bolt> m_bolts;
  std::uint32_t m_boltsMade = 0;
  std::vector<Tracer> m_tracers;
  std::vector<Flash> m_flashes;
  std::vector<Impact> m_impacts;
  std::vector<DashStreak> m_dashStreaks;
  std::vector<Seen> m_seen;
  std::uint32_t m_impactCount = 0;
  std::uint32_t m_flashCount = 0;
};

} // namespace Game
