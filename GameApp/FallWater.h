#pragma once

#include "Cascade.h"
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

// The water of the falls, which moves (ADR-100; style guide, section 7). What falls is drawn by the cascade pipeline
// from a line and a landing, and is handed over here. What leaps where it lands is made here: small shards of
// a model that is drawn in many copies (ADR-078). Where the copies are is worked out anew for every frame
// from the time alone, so that it looks the same on every machine and nothing has to be remembered.
//
// The river flows the same way (ADR-086): flat streaks of white water that drift down it, faster in its middle.

/// The models the water is made of.
enum class FallPieceKind : std::uint8_t
{
  Shard,       // what leaps at the foot of a fall
  StreakWhite, // the streaks that drift down the river
  StreakShade
};
inline constexpr std::size_t FALL_PIECE_KIND_COUNT = 3;

/// How long a streak is at a size of one, in meters, along its own X. Its origin is its middle, at the height of the water.
inline constexpr float RIVER_STREAK_LONG_METERS = 1.6f;

/// One of the models, in its own space, three vertices to a triangle, clockwise seen from the front.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeFallPieceVertices(FallPieceKind _kind);

/// Where the copies of each model are, by its kind.
using FallCopies = std::array<std::vector<Neuron::MeshCopy>, FALL_PIECE_KIND_COUNT>;

/// How large the pieces of a fall are, by its width: one for the near fall, and larger where it is wider, so
/// that a fall that is seen from far is not made of specks.
[[nodiscard]] float FallScaleOf(const Fall& _fall) noexcept;

/// The falls that come down, as they are drawn. One that lands in the river, wherever that starts, has a pool.
[[nodiscard]] std::vector<Neuron::Cascade> CascadesOf(std::span<const Fall> _falls, std::span<const RiverPoint> _river = {});

/// What leaps at the foot of some falls, and what drifts down a river whose middle is given downstream. A river of fewer than two points is none.
class FallWater
{
public:
  explicit FallWater(std::span<const Fall> _falls, std::span<const RiverPoint> _river = {});

  /// The most copies of one kind that any moment has.
  [[nodiscard]] std::size_t MostCopies(FallPieceKind _kind) const noexcept;

  /// Where everything is at a time, into `_outCopies`, which is emptied first. The same time gives the same water.
  void At(double _seconds, FallCopies& _outCopies) const;

private:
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
  std::vector<Shard> m_shards;
};

} // namespace Game
