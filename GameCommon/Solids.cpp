#include "pch.h"

#include "Solids.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

// The part of the ground a solid stands over, and how high it reaches.
struct Extent
{
  float minX = std::numeric_limits<float>::max();
  float maxX = std::numeric_limits<float>::lowest();
  float minY = std::numeric_limits<float>::max();
  float maxY = std::numeric_limits<float>::lowest();
  float minZ = std::numeric_limits<float>::max();
  float maxZ = std::numeric_limits<float>::lowest();

  void Take(const XMFLOAT3& _point) noexcept
  {
    minX = std::min(minX, _point.x);
    maxX = std::max(maxX, _point.x);
    minY = std::min(minY, _point.y);
    maxY = std::max(maxY, _point.y);
    minZ = std::min(minZ, _point.z);
    maxZ = std::max(maxZ, _point.z);
  }
  void Take(const Extent& _other) noexcept
  {
    Take(XMFLOAT3{_other.minX, _other.minY, _other.minZ});
    Take(XMFLOAT3{_other.maxX, _other.maxY, _other.maxZ});
  }
};

[[nodiscard]] Extent ExtentOf(const Box& _box) noexcept
{
  Extent extent;
  extent.Take(_box.min);
  extent.Take(_box.max);
  return extent;
}

[[nodiscard]] Extent ExtentOf(const TurnedBox& _box) noexcept
{
  // How far the turned footprint reaches along the world's X and Z.
  const float sine = std::abs(std::sin(_box.yawRadians));
  const float cosine = std::abs(std::cos(_box.yawRadians));
  const float reachX = _box.halfMeters.x * cosine + _box.halfMeters.z * sine;
  const float reachZ = _box.halfMeters.x * sine + _box.halfMeters.z * cosine;
  Extent extent;
  extent.Take(XMFLOAT3{_box.centerMeters.x - reachX, _box.centerMeters.y - _box.halfMeters.y, _box.centerMeters.z - reachZ});
  extent.Take(XMFLOAT3{_box.centerMeters.x + reachX, _box.centerMeters.y + _box.halfMeters.y, _box.centerMeters.z + reachZ});
  return extent;
}

[[nodiscard]] Extent ExtentOf(const SolidTriangle& _triangle) noexcept
{
  Extent extent;
  extent.Take(_triangle.first);
  extent.Take(_triangle.second);
  extent.Take(_triangle.third);
  return extent;
}

// A direction that moves less than this along an axis is taken to run along it.
constexpr float LEVEL = 1.0e-8f;

} // namespace

std::optional<float> XM_CALLCONV RayTurnedBoxMeters(FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters,
                                                    const TurnedBox& _box) noexcept
{
  // Seen from the box, which then lies along the axes about the origin. The box's right is (cos, 0, -sin)
  // and its front (sin, 0, cos) in the world (ADR-007).
  const float sine = std::sin(_box.yawRadians);
  const float cosine = std::cos(_box.yawRadians);
  const XMVECTOR right = XMVectorSet(cosine, 0.0f, -sine, 0.0f);
  const XMVECTOR front = XMVectorSet(sine, 0.0f, cosine, 0.0f);
  const auto seen = [&](FXMVECTOR _vector)
  {
    return XMVectorSet(XMVectorGetX(XMVector3Dot(_vector, right)), XMVectorGetY(_vector), XMVectorGetX(XMVector3Dot(_vector, front)), 0.0f);
  };
  const Box box{.min = {-_box.halfMeters.x, -_box.halfMeters.y, -_box.halfMeters.z}, .max = _box.halfMeters};
  return RayBoxMeters(seen(XMVectorSubtract(_origin, XMLoadFloat3(&_box.centerMeters))), seen(_direction), _maxMeters, box);
}

std::optional<float> XM_CALLCONV RayTriangleMeters(FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters,
                                                   const SolidTriangle& _triangle) noexcept
{
  // Möller and Trumbore: the meeting point as a share of two of the triangle's sides.
  const XMVECTOR first = XMLoadFloat3(&_triangle.first);
  const XMVECTOR sideOne = XMVectorSubtract(XMLoadFloat3(&_triangle.second), first);
  const XMVECTOR sideTwo = XMVectorSubtract(XMLoadFloat3(&_triangle.third), first);
  const XMVECTOR across = XMVector3Cross(_direction, sideTwo);
  const float facing = XMVectorGetX(XMVector3Dot(sideOne, across));
  // Against the size of the triangle, so that a small one is not taken for one seen from its edge.
  const float size = XMVectorGetX(XMVector3Length(sideOne)) * XMVectorGetX(XMVector3Length(sideTwo));
  if (std::abs(facing) <= 1.0e-6f * size)
  {
    return std::nullopt;
  }
  const XMVECTOR fromFirst = XMVectorSubtract(_origin, first);
  const float alongOne = XMVectorGetX(XMVector3Dot(fromFirst, across)) / facing;
  if (alongOne < 0.0f || alongOne > 1.0f)
  {
    return std::nullopt;
  }
  const XMVECTOR around = XMVector3Cross(fromFirst, sideOne);
  const float alongTwo = XMVectorGetX(XMVector3Dot(_direction, around)) / facing;
  if (alongTwo < 0.0f || alongOne + alongTwo > 1.0f)
  {
    return std::nullopt;
  }
  const float meters = XMVectorGetX(XMVector3Dot(sideTwo, around)) / facing;
  if (meters < 0.0f || meters > _maxMeters)
  {
    return std::nullopt;
  }
  return meters;
}

Solids::Solids(std::vector<Box> _boxes, std::vector<TurnedBox> _turnedBoxes, std::vector<SolidTriangle> _triangles)
  : m_boxes(std::move(_boxes)),
    m_turnedBoxes(std::move(_turnedBoxes)),
    m_triangles(std::move(_triangles))
{
  std::vector<Extent> extents;
  extents.reserve(m_boxes.size() + m_turnedBoxes.size() + m_triangles.size());
  std::ranges::transform(m_boxes, std::back_inserter(extents), [](const Box& _box) { return ExtentOf(_box); });
  std::ranges::transform(m_turnedBoxes, std::back_inserter(extents), [](const TurnedBox& _box) { return ExtentOf(_box); });
  std::ranges::transform(m_triangles, std::back_inserter(extents), [](const SolidTriangle& _triangle) { return ExtentOf(_triangle); });
  if (extents.empty())
  {
    return;
  }
  Extent all;
  for (const Extent& extent : extents)
  {
    all.Take(extent);
  }
  m_firstXMeters = all.minX;
  m_firstZMeters = all.minZ;
  m_lowestMeters = all.minY;
  m_highestMeters = all.maxY;
  m_squaresX = static_cast<std::int32_t>((all.maxX - all.minX) / SQUARE_METERS) + 1;
  m_squaresZ = static_cast<std::int32_t>((all.maxZ - all.minZ) / SQUARE_METERS) + 1;

  // Counted first and filled after, so that every square's solids lie together and in their order.
  m_squares.resize(static_cast<std::size_t>(m_squaresX) * static_cast<std::size_t>(m_squaresZ));
  const auto forSquaresOf = [&](const Extent& _extent, auto&& _do)
  {
    for (std::int32_t z = SquareAlongZ(_extent.minZ); z <= SquareAlongZ(_extent.maxZ); ++z)
    {
      for (std::int32_t x = SquareAlongX(_extent.minX); x <= SquareAlongX(_extent.maxX); ++x)
      {
        _do(m_squares[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_squaresX) + static_cast<std::size_t>(x)]);
      }
    }
  };
  for (const Extent& extent : extents)
  {
    forSquaresOf(extent, [](Square& _square) { ++_square.count; });
  }
  std::uint32_t first = 0;
  for (Square& square : m_squares)
  {
    square.first = first;
    first += std::exchange(square.count, 0);
  }
  m_items.resize(first);
  for (std::uint32_t item = 0; item < extents.size(); ++item)
  {
    forSquaresOf(extents[item], [&](Square& _square) { m_items[_square.first + _square.count++] = item; });
  }
}

std::int32_t Solids::SquareAlongX(float _xMeters) const noexcept
{
  return std::clamp(static_cast<std::int32_t>(std::floor((_xMeters - m_firstXMeters) / SQUARE_METERS)), 0, m_squaresX - 1);
}

std::int32_t Solids::SquareAlongZ(float _zMeters) const noexcept
{
  return std::clamp(static_cast<std::int32_t>(std::floor((_zMeters - m_firstZMeters) / SQUARE_METERS)), 0, m_squaresZ - 1);
}

std::optional<float> XM_CALLCONV Solids::RayItemMeters(std::uint32_t _item, FXMVECTOR _origin, FXMVECTOR _direction,
                                                       float _maxMeters) const noexcept
{
  if (_item < m_boxes.size())
  {
    return RayBoxMeters(_origin, _direction, _maxMeters, m_boxes[_item]);
  }
  const std::size_t afterBoxes = _item - m_boxes.size();
  if (afterBoxes < m_turnedBoxes.size())
  {
    return RayTurnedBoxMeters(_origin, _direction, _maxMeters, m_turnedBoxes[afterBoxes]);
  }
  return RayTriangleMeters(_origin, _direction, _maxMeters, m_triangles[afterBoxes - m_turnedBoxes.size()]);
}

std::optional<float> XM_CALLCONV Solids::RayMeters(FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters) const noexcept
{
  if (m_squares.empty())
  {
    return std::nullopt;
  }
  // The part of the ray that is over the squares and between the lowest and the highest solid.
  const Box around{.min = {m_firstXMeters, m_lowestMeters, m_firstZMeters},
                   .max = {m_firstXMeters + static_cast<float>(m_squaresX) * SQUARE_METERS, m_highestMeters,
                           m_firstZMeters + static_cast<float>(m_squaresZ) * SQUARE_METERS}};
  const std::optional<float> enters = RayBoxMeters(_origin, _direction, _maxMeters, around);
  if (!enters.has_value())
  {
    return std::nullopt;
  }
  XMFLOAT3 origin;
  XMFLOAT3 direction;
  XMStoreFloat3(&origin, _origin);
  XMStoreFloat3(&direction, _direction);

  // From square to square along the ray, as a line is drawn on a grid: at each step into the square
  // whose side the ray reaches first.
  const float startX = origin.x + direction.x * *enters;
  const float startZ = origin.z + direction.z * *enters;
  std::int32_t squareX = SquareAlongX(startX);
  std::int32_t squareZ = SquareAlongZ(startZ);
  const std::int32_t stepX = direction.x > 0.0f ? 1 : -1;
  const std::int32_t stepZ = direction.z > 0.0f ? 1 : -1;
  const float never = std::numeric_limits<float>::max();
  // How far along the ray the next side of a square is, and how far it is from one side to the next.
  const auto sideMeters = [&](float _originAlong, float _directionAlong, float _firstMeters, std::int32_t _square, std::int32_t _step)
  {
    if (std::abs(_directionAlong) < LEVEL)
    {
      return never;
    }
    const float side = _firstMeters + static_cast<float>(_square + (_step > 0 ? 1 : 0)) * SQUARE_METERS;
    return (side - _originAlong) / _directionAlong;
  };
  float nextX = sideMeters(origin.x, direction.x, m_firstXMeters, squareX, stepX);
  float nextZ = sideMeters(origin.z, direction.z, m_firstZMeters, squareZ, stepZ);
  const float betweenX = std::abs(direction.x) < LEVEL ? never : SQUARE_METERS / std::abs(direction.x);
  const float betweenZ = std::abs(direction.z) < LEVEL ? never : SQUARE_METERS / std::abs(direction.z);

  std::optional<float> nearest;
  while (squareX >= 0 && squareX < m_squaresX && squareZ >= 0 && squareZ < m_squaresZ)
  {
    const Square& square =
      m_squares[static_cast<std::size_t>(squareZ) * static_cast<std::size_t>(m_squaresX) + static_cast<std::size_t>(squareX)];
    for (std::uint32_t index = 0; index < square.count; ++index)
    {
      const std::optional<float> hit = RayItemMeters(m_items[square.first + index], _origin, _direction, nearest.value_or(_maxMeters));
      if (hit.has_value())
      {
        nearest = hit;
      }
    }
    // What was hit may reach into this square from a later one. It is the nearest once the ray would leave this square after it.
    const float leaves = std::min(nextX, nextZ);
    if (nearest.value_or(_maxMeters) <= leaves)
    {
      break;
    }
    if (nextX < nextZ)
    {
      squareX += stepX;
      nextX += betweenX;
    }
    else
    {
      squareZ += stepZ;
      nextZ += betweenZ;
    }
  }
  return nearest;
}

std::size_t Solids::ItemsNear(float _xMeters, float _zMeters, float _reachMeters, std::uint32_t _firstItem, std::uint32_t _lastItem,
                              std::span<std::uint32_t> _outItems) const noexcept
{
  if (m_squares.empty() || _firstItem == _lastItem)
  {
    return 0;
  }
  // Outside the squares there is nothing, and the squares at the edge must not be taken for it.
  const float lastXMeters = m_firstXMeters + static_cast<float>(m_squaresX) * SQUARE_METERS;
  const float lastZMeters = m_firstZMeters + static_cast<float>(m_squaresZ) * SQUARE_METERS;
  if (_xMeters + _reachMeters < m_firstXMeters || _xMeters - _reachMeters > lastXMeters || _zMeters + _reachMeters < m_firstZMeters ||
      _zMeters - _reachMeters > lastZMeters)
  {
    return 0;
  }
  std::size_t count = 0;
  for (std::int32_t z = SquareAlongZ(_zMeters - _reachMeters); z <= SquareAlongZ(_zMeters + _reachMeters); ++z)
  {
    for (std::int32_t x = SquareAlongX(_xMeters - _reachMeters); x <= SquareAlongX(_xMeters + _reachMeters); ++x)
    {
      const Square& square = m_squares[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_squaresX) + static_cast<std::size_t>(x)];
      for (std::uint32_t index = 0; index < square.count; ++index)
      {
        const std::uint32_t item = m_items[square.first + index];
        // A square's solids are in their order, so nothing after the last asked for is of use.
        if (item >= _lastItem)
        {
          break;
        }
        if (item < _firstItem)
        {
          continue;
        }
        if (count == _outItems.size())
        {
          return _outItems.size() + 1;
        }
        _outItems[count++] = item - _firstItem;
      }
    }
  }
  // A solid that lies over two of the squares was found twice.
  const std::span<std::uint32_t> found = _outItems.first(count);
  std::ranges::sort(found);
  return static_cast<std::size_t>(std::ranges::unique(found).begin() - found.begin());
}

std::size_t Solids::BoxesNear(float _xMeters, float _zMeters, float _reachMeters, std::span<std::uint32_t> _outBoxes) const noexcept
{
  return ItemsNear(_xMeters, _zMeters, _reachMeters, 0, static_cast<std::uint32_t>(m_boxes.size()), _outBoxes);
}

std::size_t Solids::TurnedBoxesNear(float _xMeters, float _zMeters, float _reachMeters, std::span<std::uint32_t> _outBoxes) const noexcept
{
  const auto first = static_cast<std::uint32_t>(m_boxes.size());
  return ItemsNear(_xMeters, _zMeters, _reachMeters, first, first + static_cast<std::uint32_t>(m_turnedBoxes.size()), _outBoxes);
}

std::size_t Solids::TrianglesNear(float _xMeters, float _zMeters, float _reachMeters, std::span<std::uint32_t> _outTriangles) const noexcept
{
  const auto first = static_cast<std::uint32_t>(m_boxes.size() + m_turnedBoxes.size());
  return ItemsNear(_xMeters, _zMeters, _reachMeters, first, first + static_cast<std::uint32_t>(m_triangles.size()), _outTriangles);
}

XMVECTOR XM_CALLCONV IntoTurnedBox(const TurnedBox& _box, FXMVECTOR _point) noexcept
{
  // ADR-007: the box's front is (sin yaw, 0, cos yaw) and its right is (cos yaw, 0, -sin yaw).
  const float sine = std::sin(_box.yawRadians);
  const float cosine = std::cos(_box.yawRadians);
  const float x = XMVectorGetX(_point) - _box.centerMeters.x;
  const float z = XMVectorGetZ(_point) - _box.centerMeters.z;
  return XMVectorSet(x * cosine - z * sine, XMVectorGetY(_point), x * sine + z * cosine, 0.0f);
}

XMVECTOR XM_CALLCONV OutOfTurnedBox(const TurnedBox& _box, FXMVECTOR _point) noexcept
{
  const float sine = std::sin(_box.yawRadians);
  const float cosine = std::cos(_box.yawRadians);
  const float right = XMVectorGetX(_point);
  const float front = XMVectorGetZ(_point);
  return XMVectorSet(_box.centerMeters.x + right * cosine + front * sine, XMVectorGetY(_point),
                     _box.centerMeters.z - right * sine + front * cosine, 0.0f);
}

std::optional<float> HeightOnTriangleMeters(const SolidTriangle& _triangle, float _xMeters, float _zMeters) noexcept
{
  // Seen from above: how much of each corner the place is made of.
  const float sideOneX = _triangle.second.x - _triangle.first.x;
  const float sideOneZ = _triangle.second.z - _triangle.first.z;
  const float sideTwoX = _triangle.third.x - _triangle.first.x;
  const float sideTwoZ = _triangle.third.z - _triangle.first.z;
  const float area = sideOneX * sideTwoZ - sideOneZ * sideTwoX;
  if (std::abs(area) < LEVEL)
  {
    return std::nullopt;
  }
  const float x = _xMeters - _triangle.first.x;
  const float z = _zMeters - _triangle.first.z;
  const float alongOne = (x * sideTwoZ - z * sideTwoX) / area;
  const float alongTwo = (sideOneX * z - sideOneZ * x) / area;
  if (alongOne < 0.0f || alongTwo < 0.0f || alongOne + alongTwo > 1.0f)
  {
    return std::nullopt;
  }
  return _triangle.first.y + alongOne * (_triangle.second.y - _triangle.first.y) + alongTwo * (_triangle.third.y - _triangle.first.y);
}

} // namespace Game
