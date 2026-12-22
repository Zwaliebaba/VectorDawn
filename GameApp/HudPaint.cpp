#include "pch.h"

#include "HudPaint.h"

#include "BlockText.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Game
{

namespace
{

constexpr std::uint32_t COLOR_WITHOUT_ALPHA = 0x00FFFFFFU;
constexpr float OUTLINE_PIXELS = 1.5f;
constexpr float OUTLINE_OPACITY = 0.55f;
constexpr float EDGE_OPACITY = 0.95f;
// Half an edge of an octagon that reaches one: the tangent of 22.5 degrees.
constexpr float OCTAGON_HALF_EDGE = 0.41421356f;

} // namespace

std::uint32_t WithAlpha(std::uint32_t _color, float _share) noexcept
{
  const long alpha = std::lround(std::clamp(_share, 0.0f, 1.0f) * 255.0f);
  return (_color & COLOR_WITHOUT_ALPHA) | (static_cast<std::uint32_t>(alpha) << 24U);
}

void AddOverlayRect(std::vector<Neuron::OverlayVertex>& _vertices, const HudRect& _rect, std::uint32_t _color)
{
  if (!(_rect.right > _rect.left) || !(_rect.bottom > _rect.top))
  {
    return;
  }
  _vertices.push_back({_rect.left, _rect.top, _color});
  _vertices.push_back({_rect.right, _rect.top, _color});
  _vertices.push_back({_rect.right, _rect.bottom, _color});
  _vertices.push_back({_rect.left, _rect.top, _color});
  _vertices.push_back({_rect.right, _rect.bottom, _color});
  _vertices.push_back({_rect.left, _rect.bottom, _color});
}

float PlateOutlinePixels(float _scale) noexcept
{
  return std::max(std::round(OUTLINE_PIXELS * _scale), 1.0f);
}

std::array<HudPoint, 8> OctagonOf(const HudPoint& _center, float _reachPixels) noexcept
{
  const float x = _center.x;
  const float y = _center.y;
  const float half = _reachPixels * OCTAGON_HALF_EDGE;
  return {{{x - half, y - _reachPixels},
           {x + half, y - _reachPixels},
           {x + _reachPixels, y - half},
           {x + _reachPixels, y + half},
           {x + half, y + _reachPixels},
           {x - half, y + _reachPixels},
           {x - _reachPixels, y + half},
           {x - _reachPixels, y - half}}};
}

void HudPainter::Polygon(std::span<const HudPoint> _corners, std::uint32_t _color)
{
  for (std::size_t corner = 2; corner < _corners.size(); ++corner)
  {
    m_vertices.push_back({_corners[0].x, _corners[0].y, _color});
    m_vertices.push_back({_corners[corner - 1].x, _corners[corner - 1].y, _color});
    m_vertices.push_back({_corners[corner].x, _corners[corner].y, _color});
  }
}

void HudPainter::Picture(std::span<const HudPoint> _corners, std::span<const HudPoint> _places, std::uint32_t _color)
{
  const auto add = [&](std::size_t _corner)
  {
    m_vertices.push_back(
      {_corners[_corner].x, _corners[_corner].y, _color, _places[_corner].x, _places[_corner].y, Neuron::OVERLAY_PICTURE_LAYER});
  };
  for (std::size_t corner = 2; corner < std::min(_corners.size(), _places.size()); ++corner)
  {
    add(0);
    add(corner - 1);
    add(corner);
  }
}

void HudPainter::Rect(const HudRect& _rect, std::uint32_t _color)
{
  AddOverlayRect(m_vertices, _rect, _color);
}

void HudPainter::Diamond(const HudPoint& _center, float _reachPixels, std::uint32_t _color)
{
  const std::array<HudPoint, 4> corners{{{_center.x, _center.y - _reachPixels},
                                         {_center.x + _reachPixels, _center.y},
                                         {_center.x, _center.y + _reachPixels},
                                         {_center.x - _reachPixels, _center.y}}};
  Polygon(corners, _color);
}

void HudPainter::Octagon(const HudPoint& _center, float _reachPixels, std::uint32_t _color)
{
  Polygon(OctagonOf(_center, _reachPixels), _color);
}

void HudPainter::Plate(std::span<const HudPoint> _corners, const HudPlateLook& _look)
{
  if (_corners.size() < 3)
  {
    return;
  }
  HudPoint middle;
  for (const HudPoint& corner : _corners)
  {
    middle.x += corner.x / static_cast<float>(_corners.size());
    middle.y += corner.y / static_cast<float>(_corners.size());
  }
  // The outline is the same shape with each corner moved away from the middle.
  const float outline = PlateOutlinePixels(m_scale);
  std::vector<HudPoint> grown;
  grown.reserve(_corners.size());
  for (const HudPoint& corner : _corners)
  {
    grown.push_back({corner.x + (corner.x > middle.x ? outline : -outline), corner.y + (corner.y > middle.y ? outline : -outline)});
  }
  Polygon(grown, WithAlpha(HUD_INK_COLOR, OUTLINE_OPACITY));
  Polygon(_corners, WithAlpha(HUD_SLATE_COLOR, _look.opacity));
  if (_look.edgePixels > 0.0f)
  {
    const float edge = std::max(std::round(_look.edgePixels * m_scale), 1.0f);
    Rect({_corners[0].x, _corners[0].y, _corners[1].x, _corners[0].y + edge}, WithAlpha(_look.edgeColor, EDGE_OPACITY));
  }
}

void HudPainter::Plate(const HudRect& _rect, float _cutPixels, HudCut _cut, const HudPlateLook& _look)
{
  const float topLeft = _cut == HudCut::TopLeftAndBottomRight ? _cutPixels : 0.0f;
  const float topRight = _cut == HudCut::BottomLeftAndTopRight ? _cutPixels : 0.0f;
  const float bottomRight = _cut == HudCut::BottomLeftAndTopRight ? 0.0f : _cutPixels;
  const float bottomLeft = _cut == HudCut::TopLeftAndBottomRight ? 0.0f : _cutPixels;
  // A corner that is not cut is two corners at one place, whose triangle covers nothing.
  const std::array<HudPoint, 8> corners{{{_rect.left + topLeft, _rect.top},
                                         {_rect.right - topRight, _rect.top},
                                         {_rect.right, _rect.top + topRight},
                                         {_rect.right, _rect.bottom - bottomRight},
                                         {_rect.right - bottomRight, _rect.bottom},
                                         {_rect.left + bottomLeft, _rect.bottom},
                                         {_rect.left, _rect.bottom - bottomLeft},
                                         {_rect.left, _rect.top + topLeft}}};
  Plate(corners, _look);
}

void HudPainter::Icon(HudIcon _icon, const HudPoint& _center, float _sidePixels, std::uint32_t _color)
{
  if (!m_hasIcons)
  {
    return;
  }
  const float side = std::round(_sidePixels);
  const float left = std::round(_center.x - side * 0.5f);
  const float top = std::round(_center.y - side * 0.5f);
  const float layer = LayerOf(_icon);
  const auto add = [&](float _across, float _down)
  { m_vertices.push_back({left + _across * side, top + _down * side, _color, _across, _down, layer}); };
  add(0.0f, 0.0f);
  add(1.0f, 0.0f);
  add(1.0f, 1.0f);
  add(0.0f, 0.0f);
  add(1.0f, 1.0f);
  add(0.0f, 1.0f);
}

void HudPainter::Text(std::string_view _text, float _leftPixels, float _topPixels, float _cellPixels, std::uint32_t _color)
{
  AddText(m_vertices, _text, std::floor(_leftPixels), std::floor(_topPixels), TextCellPixels(_cellPixels, m_scale), _color);
}

void HudPainter::CenteredText(std::string_view _text, float _centerPixels, float _topPixels, float _cellPixels, std::uint32_t _color)
{
  Text(_text, _centerPixels - TextWidth(_text, _cellPixels) * 0.5f, _topPixels, _cellPixels, _color);
}

void HudPainter::RightText(std::string_view _text, float _rightPixels, float _topPixels, float _cellPixels, std::uint32_t _color)
{
  Text(_text, _rightPixels - TextWidth(_text, _cellPixels), _topPixels, _cellPixels, _color);
}

float HudPainter::TextWidth(std::string_view _text, float _cellPixels) const noexcept
{
  return TextWidthPixels(_text, TextCellPixels(_cellPixels, m_scale));
}

} // namespace Game
