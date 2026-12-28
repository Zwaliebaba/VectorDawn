#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

// How deep the sea is (ADR-107), on a grid of places. The landscape build reads it off the land and the pack holds it.
// What draws the sea calms its waves by it: where somebody can wade there are none.

/// A square of places, a row along X after another, the rows along Z.
struct SeaDepths
{
  float firstXMeters = 0.0f; // where the first place lies
  float firstZMeters = 0.0f;
  float stepMeters = 0.0f;        // from one place to the next
  std::uint32_t side = 0;         // how many places a row has, and how many rows there are
  std::vector<float> depthMeters; // under the still sea; below zero the ground stands over it

  [[nodiscard]] bool IsEmpty() const noexcept
  {
    return depthMeters.empty();
  }
};

} // namespace Game
