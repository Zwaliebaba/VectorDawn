#include "pch.h"

#include "RunnerLook.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Game
{

namespace
{

constexpr std::array<MaterialTint, 1> RUNNER_TINTS{{
  {.name = L"Glow", .diffuse = {0.80f, 0.82f, 0.85f}, .emissive = {1.0f, 0.98f, 0.92f}},
}};

// The lights hold one brightness for this long, and then take another.
constexpr float FLICKERS_PER_SECOND = 18.0f;
constexpr float WEAKEST_GLOW = 0.30f;
constexpr float WEAK_GLOW = 0.55f;
// Now and then the lights all but go out for one flicker.
constexpr float DROPOUT_CHANCE = 0.12f;
constexpr float DROPOUT_GLOW = 0.08f;

// A number that looks drawn by chance for each flicker of each runner, and is the same whenever it is asked for.
[[nodiscard]] float Chance(std::uint32_t _id, std::uint32_t _flicker) noexcept
{
  std::uint32_t hash = _flicker + _id * 0x9E3779B9U;
  hash ^= hash >> 16U;
  hash *= 0x7FEB352DU;
  hash ^= hash >> 15U;
  hash *= 0x846CA68BU;
  hash ^= hash >> 16U;
  return static_cast<float>(hash & 0xFFFFU) / 65535.0f;
}

} // namespace

std::span<const MaterialTint> RunnerTints() noexcept
{
  return RUNNER_TINTS;
}

float RunnerGlow(SoldierId _id, float _seconds, float _windUp) noexcept
{
  const float seconds = std::isfinite(_seconds) ? std::max(_seconds, 0.0f) : 0.0f;
  const auto flicker = static_cast<std::uint32_t>(seconds * FLICKERS_PER_SECOND);
  const auto id = static_cast<std::uint32_t>(_id);
  const float weak =
    Chance(id, flicker) < DROPOUT_CHANCE ? DROPOUT_GLOW : WEAKEST_GLOW + (WEAK_GLOW - WEAKEST_GLOW) * Chance(id + 1U, flicker);
  const float windUp = std::isfinite(_windUp) ? std::clamp(_windUp, 0.0f, 1.0f) : 0.0f;
  return weak + (1.0f - weak) * windUp;
}

void DimGlow(std::span<const Neuron::SkinnedMaterial> _materials, float _glow, std::vector<Neuron::SkinnedMaterial>& _outMaterials)
{
  const float glow = std::clamp(_glow, 0.0f, 1.0f);
  _outMaterials.assign(_materials.begin(), _materials.end());
  for (Neuron::SkinnedMaterial& material : _outMaterials)
  {
    material.emissive = {material.emissive.x * glow, material.emissive.y * glow, material.emissive.z * glow};
  }
}

} // namespace Game
