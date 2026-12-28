#pragma once

#include <DirectXMath.h>

#include <cstdint>

namespace Neuron
{

/// Water that falls over a level edge, as the cascade pipeline draws it (ADR-105). The shaders read it field for field.
struct Cascade
{
  DirectX::XMFLOAT3 lipMeters{}; // the middle of the line the water comes over
  float halfWidthMeters = 1.0f;
  DirectX::XMFLOAT2 along{1.0f, 0.0f};   // along that line, as X and Z, of length one
  DirectX::XMFLOAT2 outward{0.0f, 1.0f}; // across it, the way the water goes, of length one
  float runMeters = 0.0f;                // how far out from the lip it lands
  float footMeters = 0.0f;               // and how high that is
  float poolMeters = 0.0f;               // how high the water stands that it lands in
  float hasPool = 0.0f;                  // one, or zero when it lands on rock
  float scale = 1.0f;                    // how large its pieces are; one for a fall a dozen meters wide
};

static_assert(sizeof(Cascade) == 13 * sizeof(float));

/// How many pieces a cascade is drawn with, by how wide and how tall it is.
struct CascadePieces
{
  std::uint32_t columns = 0; // of a sheet, each two triangles wide
  std::uint32_t rows = 0;    // of a sheet, as many as are in the air at once
  std::uint32_t lumps = 0;   // that leave the sheets
  std::uint32_t drops = 0;   // that leap where it lands
  std::uint32_t flakes = 0;  // of foam that drift out on its pool
  std::uint32_t veils = 0;   // of mist
};

[[nodiscard]] CascadePieces PiecesOf(const Cascade& _cascade) noexcept;

/// The triangles all of them come to.
[[nodiscard]] std::uint32_t TrianglesOf(const CascadePieces& _pieces) noexcept;

/// The shaders carry the water in steps of this long: a row of a sheet's corners came over the lip this long after the one below it.
inline constexpr float CASCADE_STEP_SECONDS = 0.105f; // also in CascadeVS.hlsl

/// What each piece is made of.
inline constexpr std::uint32_t CASCADE_SHEETS = 4; // also in CascadeVS.hlsl
inline constexpr std::uint32_t CASCADE_LUMP_TRIANGLES = 8;
inline constexpr std::uint32_t CASCADE_DROP_TRIANGLES = 4;
inline constexpr std::uint32_t CASCADE_FLAKE_TRIANGLES = 2;
inline constexpr std::uint32_t CASCADE_VEIL_TRIANGLES = 2;

} // namespace Neuron
