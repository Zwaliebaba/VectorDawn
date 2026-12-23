#pragma once

#include <DirectXMath.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Game
{

// What grows on the land (style guide, section 9): trees and tufts of grass. The landscape build says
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
  GrassB
};

inline constexpr std::size_t PLANT_KIND_COUNT = 12;

/// The name of each kind's model, without its ending, by the kind's number.
inline constexpr std::array<std::wstring_view, PLANT_KIND_COUNT> PLANT_MODEL_NAMES{
  L"TreeOrchard", L"TreeTallA",     L"TreeTallB",     L"TreeTallC",     L"TreeWideA", L"TreeWideB",
  L"TreeWideC",   L"TreeMisprintA", L"TreeMisprintB", L"TreeMisprintC", L"GrassA",    L"GrassB"};

/// A tree has a trunk. A tuft of grass is under 0.3 m and stops nothing.
[[nodiscard]] constexpr bool IsTree(PlantKind _kind) noexcept
{
  return _kind < PlantKind::GrassA;
}

/// One plant where it stands.
struct PlacedPlant
{
  PlantKind kind = PlantKind::TreeOrchard;
  DirectX::XMFLOAT3 placeMeters{}; // where its foot stands on the ground
  // To the right seen from above, around +Y, as a placed piece turns.
  float turnRadians = 0.0f;
  float scale = 1.0f; // 1 to 1.2: a smaller tree's crown would hang lower than 3 m
};

} // namespace Game
