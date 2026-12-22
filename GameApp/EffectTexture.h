#pragma once

#include "DdsImage.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace Game
{

/// The textures the fight's lights are drawn with (ADR-027), in the order the effect pipeline holds them
/// as layers. Each is one channel: how much of a triangle's light there is at a point. The files are in
/// Design/Art/Effect, with a note on how each was made.
enum class EffectTexture : std::uint8_t
{
  Glow,        // a soft round light
  FlashFront,  // a muzzle flash seen down the barrel
  FlashSide,   // a muzzle flash from the side: the muzzle is the middle of the left edge and the flame goes right
  Sparks,      // streaks thrown from the middle
  ShieldRipple // a ring of cells, brightest at its outer edge
};

inline constexpr std::size_t EFFECT_TEXTURE_COUNT = 5;

/// The layer of the effect pipeline that holds a texture, as a vertex names it.
[[nodiscard]] constexpr float LayerOf(EffectTexture _texture) noexcept
{
  return static_cast<float>(_texture);
}

/// The name of a texture's file.
[[nodiscard]] const wchar_t* FileOf(EffectTexture _texture) noexcept;

/// The directory that holds the effect textures, looked for under `_start` and every directory above
/// it. Empty when none of them has it. The MVP runs from inside the repository and reads the textures
/// where the design keeps them.
[[nodiscard]] std::filesystem::path FindEffectTextureDirectory(const std::filesystem::path& _start);

/// Every effect texture, in the order of `EffectTexture`, read from `_directory`. All of them or none:
/// empty when one cannot be read or they do not have one shape, and the fight is then drawn without textures.
[[nodiscard]] std::vector<Neuron::DdsImage> LoadEffectTextures(const std::filesystem::path& _directory);

} // namespace Game
