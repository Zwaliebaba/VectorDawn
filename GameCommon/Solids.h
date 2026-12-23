#pragma once

#include <DirectXMath.h>

#include "Box.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Game
{

// What stands on the ground and does not move, found by where it is (ADR-058): boxes along the axes,
// boxes turned about the vertical, and triangles. A query looks at what is near it and not at everything.

/// A box turned about the vertical: a building that does not stand square to the axes.
struct TurnedBox
{
  DirectX::XMFLOAT3 centerMeters{};
  DirectX::XMFLOAT3 halfMeters{}; // from the center to a face, along the box's own right, up and front
  float yawRadians = 0.0f;        // ADR-007: zero faces +Z and a positive yaw turns right toward +X
};

/// One triangle of something that is no box: a bridge, a deck, a cliff that leans out. It stops a ray from either side.
struct SolidTriangle
{
  DirectX::XMFLOAT3 first{};
  DirectX::XMFLOAT3 second{};
  DirectX::XMFLOAT3 third{};
};

/// A point seen from a turned box: along its right, at its own height, and along its front, from the box's center on the ground.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV IntoTurnedBox(const TurnedBox& _box, DirectX::FXMVECTOR _point) noexcept;

/// The reverse of `IntoTurnedBox`.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV OutOfTurnedBox(const TurnedBox& _box, DirectX::FXMVECTOR _point) noexcept;

/// How high a triangle is straight above or below a place on the ground, if it is over that place. A
/// triangle that stands on its edge is over no place.
[[nodiscard]] std::optional<float> HeightOnTriangleMeters(const SolidTriangle& _triangle, float _xMeters, float _zMeters) noexcept;

/// The distance along a ray at which it enters a turned box, if it does so within `_maxMeters`.
/// `_direction` has length one. A ray that starts inside the box hits at distance zero.
[[nodiscard]] std::optional<float> XM_CALLCONV RayTurnedBoxMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                                  float _maxMeters, const TurnedBox& _box) noexcept;

/// The distance along a ray at which it meets a triangle, from either side, if it does so within
/// `_maxMeters`. `_direction` has length one. A ray that runs in the triangle's own flat misses it.
[[nodiscard]] std::optional<float> XM_CALLCONV RayTriangleMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                                 float _maxMeters, const SolidTriangle& _triangle) noexcept;

/// Everything solid that stands on a piece of ground, kept in squares of ground so that a query reads
/// only the squares it touches.
class Solids
{
public:
  /// How wide a square is. Smaller than most buildings are far apart, and larger than most of them.
  static constexpr float SQUARE_METERS = 16.0f;

  Solids() = default;
  Solids(std::vector<Box> _boxes, std::vector<TurnedBox> _turnedBoxes, std::vector<SolidTriangle> _triangles);

  [[nodiscard]] const std::vector<Box>& Boxes() const noexcept
  {
    return m_boxes;
  }
  [[nodiscard]] const std::vector<TurnedBox>& TurnedBoxes() const noexcept
  {
    return m_turnedBoxes;
  }
  [[nodiscard]] const std::vector<SolidTriangle>& Triangles() const noexcept
  {
    return m_triangles;
  }

  /// The distance along a ray to the nearest solid, if one is within `_maxMeters`. `_direction` has length one.
  [[nodiscard]] std::optional<float> XM_CALLCONV RayMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                           float _maxMeters) const noexcept;

  /// The boxes along the axes that can be within `_reachMeters` of a point on the ground, as numbers into
  /// `Boxes()`, lowest first and each once: written to `_outBoxes`, and how many there are is returned.
  /// When there are more than `_outBoxes` holds, it returns one more than that and the caller reads every box.
  [[nodiscard]] std::size_t BoxesNear(float _xMeters, float _zMeters, float _reachMeters,
                                      std::span<std::uint32_t> _outBoxes) const noexcept;
  /// The same for the turned boxes, as numbers into `TurnedBoxes()`.
  [[nodiscard]] std::size_t TurnedBoxesNear(float _xMeters, float _zMeters, float _reachMeters,
                                            std::span<std::uint32_t> _outBoxes) const noexcept;
  /// The same for the triangles, as numbers into `Triangles()`.
  [[nodiscard]] std::size_t TrianglesNear(float _xMeters, float _zMeters, float _reachMeters,
                                          std::span<std::uint32_t> _outTriangles) const noexcept;

private:
  // What a square holds: a run of `m_items`.
  struct Square
  {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
  };

  [[nodiscard]] std::int32_t SquareAlongX(float _xMeters) const noexcept;
  [[nodiscard]] std::int32_t SquareAlongZ(float _zMeters) const noexcept;
  // The solids numbered from `_firstItem` up to `_lastItem` that can be within reach, counted from `_firstItem`.
  [[nodiscard]] std::size_t ItemsNear(float _xMeters, float _zMeters, float _reachMeters, std::uint32_t _firstItem, std::uint32_t _lastItem,
                                      std::span<std::uint32_t> _outItems) const noexcept;
  [[nodiscard]] std::optional<float> XM_CALLCONV RayItemMeters(std::uint32_t _item, DirectX::FXMVECTOR _origin,
                                                               DirectX::FXMVECTOR _direction, float _maxMeters) const noexcept;

  std::vector<Box> m_boxes;
  std::vector<TurnedBox> m_turnedBoxes;
  std::vector<SolidTriangle> m_triangles;
  // The squares row by row along +X, rows along +Z, from (m_firstXMeters, m_firstZMeters).
  std::vector<Square> m_squares;
  // Numbers of solids: the boxes, then the turned boxes, then the triangles. Within a square lowest first.
  std::vector<std::uint32_t> m_items;
  float m_firstXMeters = 0.0f;
  float m_firstZMeters = 0.0f;
  float m_lowestMeters = 0.0f;
  float m_highestMeters = 0.0f;
  std::int32_t m_squaresX = 0;
  std::int32_t m_squaresZ = 0;
};

} // namespace Game
