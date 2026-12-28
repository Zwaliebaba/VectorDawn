#include "pch.h"

#include "Cascade.h"

#include <algorithm>
#include <cmath>

namespace Neuron
{

namespace
{

constexpr float GRAVITY_METERS_PER_SECOND_SQUARED = 9.81f;
constexpr float COLUMN_METERS = 0.42f;
constexpr std::uint32_t FEWEST_COLUMNS = 6;
// Rows that are coming over the lip or have just landed, beside those in the air.
constexpr std::uint32_t ROWS_AT_THE_ENDS = 3;
constexpr float LUMPS_PER_SQUARE_METER = 3.2f;
constexpr float DROPS_PER_METER = 110.0f;
constexpr float FLAKES_PER_METER = 40.0f;
constexpr float VEILS_PER_METER_ON_ROCK = 1.5f;
constexpr float VEILS_PER_METER_ON_A_POOL = 3.0f;

[[nodiscard]] std::uint32_t Count(float _pieces, float _fewest, float _most) noexcept
{
  return static_cast<std::uint32_t>(std::lround(std::clamp(_pieces, _fewest, _most)));
}

} // namespace

CascadePieces PiecesOf(const Cascade& _cascade) noexcept
{
  const float wideMeters = 2.0f * _cascade.halfWidthMeters;
  const float tallMeters = _cascade.lipMeters.y - _cascade.footMeters;
  if (wideMeters <= 0.0f || tallMeters <= 0.0f || _cascade.scale <= 0.0f)
  {
    return {};
  }
  const float fallSeconds = std::sqrt(2.0f * tallMeters / GRAVITY_METERS_PER_SECOND_SQUARED);
  const bool hasPool = _cascade.hasPool != 0.0f;
  return {.columns = std::max(FEWEST_COLUMNS, Count(wideMeters / (COLUMN_METERS * _cascade.scale), 0.0f, 200.0f)),
          .rows = static_cast<std::uint32_t>(fallSeconds / CASCADE_STEP_SECONDS) + ROWS_AT_THE_ENDS,
          .lumps = Count(wideMeters * tallMeters * LUMPS_PER_SQUARE_METER / std::pow(_cascade.scale, 1.5f), 30.0f, 3000.0f),
          .drops = Count(wideMeters * DROPS_PER_METER / _cascade.scale, 80.0f, 3000.0f),
          .flakes = hasPool ? Count(wideMeters * FLAKES_PER_METER / _cascade.scale, 40.0f, 1500.0f) : 0U,
          .veils = Count(wideMeters * (hasPool ? VEILS_PER_METER_ON_A_POOL : VEILS_PER_METER_ON_ROCK), 5.0f, 60.0f)};
}

std::uint32_t TrianglesOf(const CascadePieces& _pieces) noexcept
{
  return CASCADE_SHEETS * _pieces.columns * _pieces.rows * 2 + _pieces.lumps * CASCADE_LUMP_TRIANGLES +
         _pieces.drops * CASCADE_DROP_TRIANGLES + _pieces.flakes * CASCADE_FLAKE_TRIANGLES + _pieces.veils * CASCADE_VEIL_TRIANGLES;
}

} // namespace Neuron
