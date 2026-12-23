#pragma once

#include "Fall.h"
#include "MeshCopy.h"
#include "MeshVertex.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

// The water of the falls, which moves (ADR-084; style guide, section 7): slabs that slide down at different
// speeds, each column at its own, and shards that leap where they land. No smooth texture and no mist. It is
// a few small models drawn in many copies (ADR-078), and where the copies are is worked out anew for every frame
// from the time alone, so that it looks the same on every machine and nothing has to be remembered.
//
// The river flows the same way (ADR-086): flat streaks of white water that drift down it, faster in its middle.

/// The models the water is made of.
enum class FallPieceKind : std::uint8_t
{
  SlabWhite,
  SlabShade,
  SlabLight,
  Shard,
  StreakWhite, // the streaks that drift down the river
  StreakShade
};
inline constexpr std::size_t FALL_PIECE_KIND_COUNT = 6;

/// How wide and tall a slab is at a size of one, in meters. Its origin is the middle of its upper edge, so
/// that it grows down from the lip and is used up from below where it lands.
inline constexpr float FALL_SLAB_WIDE_METERS = 1.0f;
inline constexpr float FALL_SLAB_TALL_METERS = 2.4f;

/// How long a streak is at a size of one, in meters, along its own X. Its origin is its middle, at the height of the water.
inline constexpr float RIVER_STREAK_LONG_METERS = 1.6f;

/// One of the models, in its own space, three vertices to a triangle, clockwise seen from the front.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeFallPieceVertices(FallPieceKind _kind);

/// Where the copies of each model are, by its kind.
using FallCopies = std::array<std::vector<Neuron::MeshCopy>, FALL_PIECE_KIND_COUNT>;

/// The water of some falls, and of a river whose middle is given downstream. A river of fewer than two points is none.
class FallWater
{
public:
  explicit FallWater(std::span<const Fall> _falls, std::span<const RiverPoint> _river = {});

  /// The most copies of one kind that any moment has.
  [[nodiscard]] std::size_t MostCopies(FallPieceKind _kind) const noexcept;

  /// Where everything is at a time, into `_outCopies`, which is emptied first. The same time gives the same water.
  void At(double _seconds, FallCopies& _outCopies) const;

private:
  struct Slab
  {
    DirectX::XMFLOAT3 lipMeters{}; // where the middle of its upper edge comes over
    DirectX::XMFLOAT3 way{};       // down the fall, of length one
    float pathMeters = 0.0f;       // from the lip to where it lands
    float loopMeters = 0.0f;       // how far it has gone when it comes over again, which is at least the path
    float startMeters = 0.0f;
    float metersPerSecond = 0.0f;
    float size = 1.0f;
    float turnRadians = 0.0f;
    FallPieceKind kind = FallPieceKind::SlabWhite;
  };
  struct Shard
  {
    DirectX::XMFLOAT3 fromMeters{};
    DirectX::XMFLOAT3 metersPerSecond{};
    float lifeSeconds = 0.0f;   // from the leap until it is back at the height it left
    float periodSeconds = 0.0f; // from one leap to the next
    float startSeconds = 0.0f;
    float size = 1.0f;
    float turnsPerSecond = 0.0f;
  };

  struct Streak
  {
    float startMeters = 0.0f; // how far down the river it is at the time zero
    float metersPerSecond = 0.0f;
    float across = 0.0f; // where between the banks it drifts: -1 and 1 are the river's half width to either side
    float size = 1.0f;
    FallPieceKind kind = FallPieceKind::StreakWhite;
  };

  std::vector<RiverPoint> m_river;
  std::vector<float> m_riverMeters; // how far down the river each of its points is
  std::vector<Streak> m_streaks;
  std::vector<Slab> m_slabs;
  std::vector<Shard> m_shards;
};

} // namespace Game
