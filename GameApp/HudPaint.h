#pragma once

#include "HudIcon.h"
#include "OverlayVertex.h"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace Game
{

// What the parts of the HUD are painted with (ADR-051; Design/05-hud.md, section 4), sRGB. A color means one thing,
// as it does in the world: lime is the Canon's, red the enemies of the order, and what can be chosen is pale.
inline constexpr std::uint32_t HUD_INK_COLOR = Neuron::PackColor(8, 11, 14, 255);     // outlines, and what a bar has lost
inline constexpr std::uint32_t HUD_DEEP_COLOR = Neuron::PackColor(26, 35, 43, 255);   // what the portrait and the map lie on
inline constexpr std::uint32_t HUD_SLATE_COLOR = Neuron::PackColor(43, 52, 62, 255);  // a plate
inline constexpr std::uint32_t HUD_LIT_COLOR = Neuron::PackColor(117, 129, 135, 255); // its lit edge
inline constexpr std::uint32_t HUD_PALE_COLOR = Neuron::PackColor(232, 236, 240, 255);
inline constexpr std::uint32_t HUD_LIME_COLOR = Neuron::PackColor(140, 255, 31, 255);
inline constexpr std::uint32_t HUD_RED_COLOR = Neuron::PackColor(255, 58, 44, 255);

/// A part of the picture, in pixels from its top left corner.
struct HudRect
{
  float left = 0.0f;
  float top = 0.0f;
  float right = 0.0f;
  float bottom = 0.0f;
};

struct HudPoint
{
  float x = 0.0f;
  float y = 0.0f;
};

/// `_color` with `_share` of full strength as its alpha, from 0 to 1.
[[nodiscard]] std::uint32_t WithAlpha(std::uint32_t _color, float _share) noexcept;

/// A rectangle of an overlay.
void AddOverlayRect(std::vector<Neuron::OverlayVertex>& _vertices, const HudRect& _rect, std::uint32_t _color);

/// The corners of a plate that are cut off at 45 degrees.
enum class HudCut : std::uint8_t
{
  BottomCorners,
  BottomLeftAndTopRight,
  TopLeftAndBottomRight
};

/// How a plate looks: slate, with one lit edge along its top.
struct HudPlateLook
{
  float opacity = 0.8f;
  std::uint32_t edgeColor = HUD_LIT_COLOR;
  float edgePixels = 2.0f; // of a picture 1080 high; zero for none
};

/// Adds the shapes the HUD is made of to an overlay. Points and lengths are in the picture's own pixels, but for
/// the size of a text's cell and of a plate's edge, which are those of a picture 1080 high.
class HudPainter
{
public:
  /// `_hasIcons` is false when the icons could not be read. They are then left out, because a layer the overlay
  /// does not have would be a plain square.
  HudPainter(std::vector<Neuron::OverlayVertex>& _vertices, float _scale, bool _hasIcons) noexcept
    : m_vertices(_vertices),
      m_scale(_scale),
      m_hasIcons(_hasIcons)
  {
  }

  [[nodiscard]] float Scale() const noexcept
  {
    return m_scale;
  }

  /// A shape that bulges outward everywhere, its corners in order around it.
  void Polygon(std::span<const HudPoint> _corners, std::uint32_t _color);
  /// The same, showing the overlay's picture. `_places` are where in the picture each corner is.
  void Picture(std::span<const HudPoint> _corners, std::span<const HudPoint> _places, std::uint32_t _color);
  void Rect(const HudRect& _rect, std::uint32_t _color);
  /// A square that stands on its corner.
  void Diamond(const HudPoint& _center, float _reachPixels, std::uint32_t _color);
  /// An octagon with level edges. `_reachPixels` is from its middle to an edge.
  void Octagon(const HudPoint& _center, float _reachPixels, std::uint32_t _color);

  /// A plate with a dark outline. The first two corners are the ends of its top edge.
  void Plate(std::span<const HudPoint> _corners, const HudPlateLook& _look);
  void Plate(const HudRect& _rect, float _cutPixels, HudCut _cut, const HudPlateLook& _look);

  void Icon(HudIcon _icon, const HudPoint& _center, float _sidePixels, std::uint32_t _color);

  /// A line of text by its left edge, its middle or its right edge.
  void Text(std::string_view _text, float _leftPixels, float _topPixels, float _cellPixels, std::uint32_t _color);
  void CenteredText(std::string_view _text, float _centerPixels, float _topPixels, float _cellPixels, std::uint32_t _color);
  void RightText(std::string_view _text, float _rightPixels, float _topPixels, float _cellPixels, std::uint32_t _color);
  [[nodiscard]] float TextWidth(std::string_view _text, float _cellPixels) const noexcept;

private:
  std::vector<Neuron::OverlayVertex>& m_vertices;
  float m_scale;
  bool m_hasIcons;
};

/// How far a plate's outline reaches past it.
[[nodiscard]] float PlateOutlinePixels(float _scale) noexcept;

/// The corners of an octagon with level edges, in order around it.
[[nodiscard]] std::array<HudPoint, 8> OctagonOf(const HudPoint& _center, float _reachPixels) noexcept;

} // namespace Game
