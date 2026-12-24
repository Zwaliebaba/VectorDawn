#include "pch.h"

#include "Minimap.h"

#include "GroundRelief.h"
#include "OrderGuide.h"

#include <array>
#include <cmath>
#include <cstddef>

namespace Game
{

namespace
{

// Sizes in pixels of a picture 1080 high.
constexpr float MAP_REACH_PIXELS = 104.0f; // from the middle to an edge
constexpr float MAP_X_PIXELS = 134.0f;     // from the right corner of the HUD to the middle
constexpr float MAP_Y_PIXELS = 126.0f;
constexpr float SITE_HALF_PIXELS = 4.0f;
constexpr float MARK_ICON_PIXELS = 26.0f;
constexpr float MARK_BACK_SHARE = 0.62f; // of the icon's side, from its middle to a corner of the dark diamond behind it
constexpr float ARROW_PIXELS = 13.0f;
// A mark stays inside this share of the map's reach, so that all of it is on the map.
constexpr float FARTHEST_MARK = 0.86f;

// The light parts of the relief are this pale, and the dark ones are what lies under it.
constexpr std::uint32_t RELIEF_COLOR = Neuron::PackColor(186, 206, 222, 255);

void AddMark(HudPainter& _painter, const HudPoint& _map, float _reach, HudIcon _icon, HudPoint _away)
{
  const float scale = _painter.Scale();
  const float farthest = _reach * FARTHEST_MARK;
  const float distance = std::hypot(_away.x, _away.y);
  if (distance > farthest)
  {
    // Off the map: it waits a little inside the edge, with an arrow past it that points the way.
    const HudPoint toward{_away.x / distance, _away.y / distance};
    const float held = farthest - 4.0f * scale;
    _away = {toward.x * held, toward.y * held};
    const auto at = [&](float _alongPixels, float _acrossPixels)
    {
      return HudPoint{_map.x + _away.x + (toward.x * _alongPixels - toward.y * _acrossPixels) * scale,
                      _map.y + _away.y + (toward.y * _alongPixels + toward.x * _acrossPixels) * scale};
    };
    _painter.Polygon(std::array<HudPoint, 3>{at(22.0f, 0.0f), at(14.0f, 7.0f), at(14.0f, -7.0f)}, HUD_LIME_COLOR);
  }
  const HudPoint middle{_map.x + _away.x, _map.y + _away.y};
  _painter.Diamond(middle, MARK_ICON_PIXELS * MARK_BACK_SHARE * scale, WithAlpha(HUD_INK_COLOR, 0.6f));
  _painter.Icon(_icon, middle, MARK_ICON_PIXELS * scale, HUD_LIME_COLOR);
}

void AddArrow(HudPainter& _painter, const HudPoint& _map, float _yawRadians, float _size, std::uint32_t _color)
{
  // The tip, a back corner, the notch between them, and the other back corner. It is hollow at the back, so it is drawn as its two halves.
  const auto at = [&](float _turnRadians, float _pixels)
  {
    const float length = _pixels * _size * _painter.Scale();
    return HudPoint{_map.x + std::sin(_yawRadians + _turnRadians) * length, _map.y - std::cos(_yawRadians + _turnRadians) * length};
  };
  const HudPoint tip = at(0.0f, ARROW_PIXELS);
  const HudPoint notch = at(DirectX::XM_PI, 4.0f);
  _painter.Polygon(std::array<HudPoint, 3>{tip, at(2.5f, 11.0f), notch}, _color);
  _painter.Polygon(std::array<HudPoint, 3>{tip, notch, at(-2.5f, 11.0f)}, _color);
}

} // namespace

void AddMinimap(HudPainter& _painter, const HudLayout& _layout, const Arena& _arena, const OrderBoard& _board,
                const DirectX::XMFLOAT3& _ownFeet, float _yawRadians)
{
  const float scale = _layout.scale;
  const float reach = MAP_REACH_PIXELS * scale;
  const HudPoint map{std::round(_layout.right - MAP_X_PIXELS * scale), std::round(MAP_Y_PIXELS * scale)};
  _painter.Octagon(map, reach + 7.0f * scale, WithAlpha(HUD_INK_COLOR, 0.8f));
  _painter.Octagon(map, reach + 5.0f * scale, HUD_LIT_COLOR);
  _painter.Octagon(map, reach + 2.0f * scale, HUD_DEEP_COLOR);

  // The ground. Each corner of the map is a point of the land, and the relief says where that is in the picture.
  const float metersPerPixel = MINIMAP_REACH_METERS / reach;
  const std::array<HudPoint, 8> corners = OctagonOf(map, reach);
  std::array<HudPoint, 8> places{};
  for (std::size_t corner = 0; corner < corners.size(); ++corner)
  {
    const DirectX::XMFLOAT2 place = ReliefPointOf(_arena.Ground(), _ownFeet.x + (corners[corner].x - map.x) * metersPerPixel,
                                                  _ownFeet.z - (corners[corner].y - map.y) * metersPerPixel);
    places[corner] = {place.x, place.y};
  }
  _painter.Picture(corners, places, RELIEF_COLOR);

  // From the middle of the map to a place of the land. North is up, and north is +Z.
  const auto awayTo = [&](float _xMeters, float _zMeters)
  { return HudPoint{(_xMeters - _ownFeet.x) / metersPerPixel, (_ownFeet.z - _zMeters) / metersPerPixel}; };
  for (std::size_t number = 0; number < _arena.Sites().size(); ++number)
  {
    const Arena::SiteDesc& site = _arena.Sites()[number];
    const HudPoint away = awayTo(site.xMeters, site.zMeters);
    const bool isOrdered = _board.stage == OrderStage::Out && _board.active.site == number;
    if (isOrdered || std::hypot(away.x, away.y) > reach * 0.9f)
    {
      continue;
    }
    const float half = SITE_HALF_PIXELS * scale;
    const HudPoint middle{map.x + away.x, map.y + away.y};
    _painter.Rect({middle.x - half - scale, middle.y - half - scale, middle.x + half + scale, middle.y + half + scale},
                  WithAlpha(HUD_INK_COLOR, 0.7f));
    _painter.Rect({middle.x - half, middle.y - half, middle.x + half, middle.y + half}, HUD_PALE_COLOR);
  }
  AddMark(_painter, map, reach, HudIcon::Hub, awayTo(_arena.Hub().xMeters, _arena.Hub().zMeters));
  if (_board.stage == OrderStage::Out && _board.active.site < _arena.Sites().size())
  {
    // At a printer the mark is on the feed to go for (ADR-094), as it is in the picture.
    const Arena::SiteDesc& site = _arena.Sites()[_board.active.site];
    const DirectX::XMFLOAT3 place = DestinationOf(_arena, _board).value_or(DirectX::XMFLOAT3{site.xMeters, 0.0f, site.zMeters});
    AddMark(_painter, map, reach, HudIcon::OrderClear, awayTo(place.x, place.z));
    // The generators that run, in red where a soldier is shutting one off (ADR-096).
    for (std::size_t feed = 0; _board.active.kind == OrderKind::Restart && feed < site.feeds.size(); ++feed)
    {
      const HudPoint away = awayTo(site.feeds[feed].xMeters, site.feeds[feed].zMeters);
      if ((_board.feedsDone >> feed & 1U) == 0 || std::hypot(away.x, away.y) > reach * 0.9f)
      {
        continue;
      }
      const float half = SITE_HALF_PIXELS * scale;
      const HudPoint middle{map.x + away.x, map.y + away.y};
      _painter.Rect({middle.x - half - scale, middle.y - half - scale, middle.x + half + scale, middle.y + half + scale},
                    WithAlpha(HUD_INK_COLOR, 0.7f));
      _painter.Rect({middle.x - half, middle.y - half, middle.x + half, middle.y + half},
                    (_board.feedsAtRisk >> feed & 1U) != 0 ? HUD_RED_COLOR : HUD_LIME_COLOR);
    }
  }

  AddArrow(_painter, map, _yawRadians, 1.35f, HUD_INK_COLOR);
  AddArrow(_painter, map, _yawRadians, 1.0f, HUD_PALE_COLOR);
  _painter.CenteredText("N", map.x, map.y - reach + 6.0f * scale, 2.0f, HUD_PALE_COLOR);
}

} // namespace Game
