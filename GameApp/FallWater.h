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

/// The models the water is made of.
enum class FallPieceKind : std::uint8_t
{
  SlabWhite,
  SlabShade,
  SlabLight,
  Shard
};
inline constexpr std::size_t FALL_PIECE_KIND_COUNT = 4;

/// How wide and tall a slab is at a size of one, in meters. Its origin is the middle of its upper edge, so
/// that it grows down from the lip and is used up from below where it lands.
inline constexpr float FALL_SLAB_WIDE_METERS = 1.0f;
inline constexpr float FALL_SLAB_TALL_METERS = 2.4f;

/// One of the models, in its own space, three vertices to a triangle, clockwise seen from the front.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeFallPieceVertices(FallPieceKind _kind);

/// Where the copies of each model are, by its kind.
using FallCopies = std::array<std::vector<Neuron::MeshCopy>, FALL_PIECE_KIND_COUNT>;

/// The water of some falls.
class FallWater
{
public:
  explicit FallWater(std::span<const Fall> _falls);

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

  std::vector<Slab> m_slabs;
  std::vector<Shard> m_shards;
};

} // namespace Game
