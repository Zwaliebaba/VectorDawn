#pragma once

#include <DirectXMath.h>

namespace Game
{

/// A fall of water (style guide, section 7), as the landscape build writes it into the pack (ADR-084): the
/// line the water comes over, and where it lands. What is drawn of it is made from this and moves; it
/// stops nothing.
struct Fall
{
  DirectX::XMFLOAT3 lipMeters{};         // the middle of the line the water comes over
  DirectX::XMFLOAT2 along{1.0f, 0.0f};   // along that line, level, as X and Z, of length one
  DirectX::XMFLOAT2 outward{0.0f, 1.0f}; // level and across it, the way the water goes, of length one
  float halfWidthMeters = 1.0f;
  float runMeters = 0.0f;  // how far out from the lip the water lands
  float footMeters = 0.0f; // and how high that is
};

/// A point of the middle of a river (ADR-086), from where it starts to where it ends: the water flows from each
/// to the next. What is drawn moving on the river is made from these; they stop nothing.
struct RiverPoint
{
  float xMeters = 0.0f;
  float zMeters = 0.0f;
  float halfWidthMeters = 1.0f;
  float waterMeters = 0.0f; // how high the water stands there
};

} // namespace Game
