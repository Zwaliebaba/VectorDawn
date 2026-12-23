#pragma once

#include "Box.h"

#include <DirectXMath.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Game
{

// What grows on the land (style guide, section 9): trees, tufts of grass, and the simple trees of the far woods. The landscape build says
// where each stands and writes that into the pack (ADR-080); the game draws many copies of a few models.

/// Which plant. The numbers are the pack's, in the order of PLANTS in Design/Art/Blender/build_landscape.py.
enum class PlantKind : std::uint8_t
{
  TreeOrchard,
  TreeTallA,
  TreeTallB,
  TreeTallC,
  TreeWideA,
  TreeWideB,
  TreeWideC,
  TreeMisprintA,
  TreeMisprintB,
  TreeMisprintC,
  GrassA,
  GrassB,
  TreeFarTall, // the trees of the woods that are only looked at (ADR-088)
  TreeFarWide
};

inline constexpr std::size_t PLANT_KIND_COUNT = 14;

/// The name of each kind's model, without its ending, by the kind's number.
inline constexpr std::array<std::wstring_view, PLANT_KIND_COUNT> PLANT_MODEL_NAMES{
  L"TreeOrchard",   L"TreeTallA",     L"TreeTallB",     L"TreeTallC", L"TreeWideA", L"TreeWideB",   L"TreeWideC",
  L"TreeMisprintA", L"TreeMisprintB", L"TreeMisprintC", L"GrassA",    L"GrassB",    L"TreeFarTall", L"TreeFarWide"};

/// A tree has a trunk that stops people and shots. A tuft of grass is under 0.3 m and stops nothing, and neither
/// does a far tree, which stands where nobody comes.
[[nodiscard]] constexpr bool IsTree(PlantKind _kind) noexcept
{
  return _kind < PlantKind::GrassA;
}

/// A tree of the far woods: a simpler model, on land that is only looked at. It stops nothing and throws no shadow.
[[nodiscard]] constexpr bool IsFarTree(PlantKind _kind) noexcept
{
  return _kind >= PlantKind::TreeFarTall;
}

/// One plant where it stands.
struct PlacedPlant
{
  PlantKind kind = PlantKind::TreeOrchard;
  DirectX::XMFLOAT3 placeMeters{}; // where its foot stands on the ground
  // To the right seen from above, around +Y, as a placed piece turns.
  float turnRadians = 0.0f;
  float scale = 1.0f; // 1 to 1.2: a smaller tree's crown would hang lower than 3 m. A far tree is 1 to 1.5
};

/// Half the width of the block around a trunk, and how high it reaches: to where the crown starts. Both are
/// of a tree at its own size (TRUNK and CROWN_METERS in Design/Art/Landscape/tools/pieces.py).
inline constexpr float TRUNK_HALF_METERS = 0.45f;
inline constexpr float TRUNK_TOP_METERS = 3.0f;
/// And how far it reaches into the ground, as every block that stands on the ground does.
inline constexpr float TRUNK_SUNK_METERS = 0.5f;

/// What a tree stops people and shots with: an upright block around its trunk, from the ground to its crown.
/// Its sides lie along the axes however the tree is turned. The crown stops nothing, and neither does grass,
/// so this is asked of trees only.
[[nodiscard]] inline Box TrunkOf(const PlacedPlant& _tree) noexcept
{
  const float half = TRUNK_HALF_METERS * _tree.scale;
  return {.min = {_tree.placeMeters.x - half, _tree.placeMeters.y - TRUNK_SUNK_METERS, _tree.placeMeters.z - half},
          .max = {_tree.placeMeters.x + half, _tree.placeMeters.y + TRUNK_TOP_METERS * _tree.scale, _tree.placeMeters.z + half}};
}

} // namespace Game
