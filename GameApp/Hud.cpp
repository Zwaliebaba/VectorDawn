#include "pch.h"

#include "Hud.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace Game
{

namespace
{

using Neuron::OverlayVertex;

// Sizes in pixels of a picture 1080 high. LayOutHud scales them to the picture there is.
constexpr float DESIGN_HEIGHT_PIXELS = 1080.0f;
constexpr float SMALLEST_SCALE = 0.5f;

constexpr float BAR_WIDTH_PIXELS = 360.0f;
constexpr float WIDEST_BAR_SHARE = 0.8f; // of the picture's width
constexpr float SHIELD_BAR_HEIGHT_PIXELS = 10.0f;
constexpr float PLATING_BAR_HEIGHT_PIXELS = 14.0f;
constexpr float BAR_GAP_PIXELS = 8.0f;
constexpr float BAR_BOTTOM_MARGIN_PIXELS = 56.0f;
constexpr float BAR_BORDER_PIXELS = 3.0f;

constexpr float OUTLINE_PIXELS = 1.0f;
constexpr float CROSSHAIR_THICKNESS_PIXELS = 2.0f;
constexpr float CROSSHAIR_DOT_PIXELS = 2.0f;

// The crosshair says which weapon is in hand: tight with a dot for the pulse rifle, open for the autorifle.
struct CrosshairShape
{
  float gapPixels;    // from the middle to where a tick starts
  float lengthPixels; // of a tick
  bool dot;
};
constexpr CrosshairShape PULSE_RIFLE_CROSSHAIR{.gapPixels = 6.0f, .lengthPixels = 9.0f, .dot = true};
constexpr CrosshairShape AUTORIFLE_CROSSHAIR{.gapPixels = 11.0f, .lengthPixels = 6.0f, .dot = false};

// The mark is four strokes on the diagonals around the crosshair.
constexpr float MARKER_INNER_PIXELS = 9.0f;
constexpr float MARKER_OUTER_PIXELS = 19.0f;
constexpr float KILL_MARKER_OUTER_PIXELS = 25.0f;
constexpr float MARKER_THICKNESS_PIXELS = 2.5f;
constexpr float DIAGONAL = 0.70710678f;

// How the fight stands, as rows of marks at the top of the picture.
constexpr float STANDING_TOP_MARGIN_PIXELS = 36.0f;
constexpr float STANDING_SIDE_MARGIN_PIXELS = 48.0f;
constexpr float STANDING_ROW_GAP_PIXELS = 26.0f;
constexpr float MARK_GAP_PIXELS = 6.0f;
constexpr float ROW_BORDER_PIXELS = 5.0f;
// A wave is an upright bar, and five waves are a block as high.
constexpr float WAVE_MARK_HEIGHT_PIXELS = 16.0f;
constexpr float WAVE_ONE_WIDTH_PIXELS = 5.0f;
constexpr float WAVE_FIVE_WIDTH_PIXELS = 16.0f;
// A soldier still standing is a square on its corner.
constexpr float SOLDIER_MARK_REACH_PIXELS = 6.0f; // from its middle to a corner
// A death is a cross, and five deaths are a larger one.
constexpr float DEATH_ONE_REACH_PIXELS = 5.0f;
constexpr float DEATH_FIVE_REACH_PIXELS = 9.0f;
constexpr float DEATH_THICKNESS_PIXELS = 2.5f;

constexpr std::uint32_t COLOR_WITHOUT_ALPHA = 0x00FFFFFFU;

// `_color` at `_share` of full strength, from 0 to 1.
[[nodiscard]] std::uint32_t Faded(std::uint32_t _color, float _share) noexcept
{
  const long alpha = std::lround(std::clamp(_share, 0.0f, 1.0f) * 255.0f);
  return (_color & COLOR_WITHOUT_ALPHA) | (static_cast<std::uint32_t>(alpha) << 24U);
}

struct Point
{
  float x;
  float y;
};

// Two triangles over four corners given in order around the shape.
void AddQuad(std::vector<OverlayVertex>& _vertices, const Point& _a, const Point& _b, const Point& _c, const Point& _d,
             std::uint32_t _color)
{
  _vertices.push_back({_a.x, _a.y, _color});
  _vertices.push_back({_b.x, _b.y, _color});
  _vertices.push_back({_c.x, _c.y, _color});
  _vertices.push_back({_a.x, _a.y, _color});
  _vertices.push_back({_c.x, _c.y, _color});
  _vertices.push_back({_d.x, _d.y, _color});
}

void AddRect(std::vector<OverlayVertex>& _vertices, const HudRect& _rect, std::uint32_t _color)
{
  if (!(_rect.right > _rect.left) || !(_rect.bottom > _rect.top))
  {
    return;
  }
  AddQuad(_vertices, {_rect.left, _rect.top}, {_rect.right, _rect.top}, {_rect.right, _rect.bottom}, {_rect.left, _rect.bottom}, _color);
}

[[nodiscard]] HudRect Grown(const HudRect& _rect, float _pixels) noexcept
{
  return {_rect.left - _pixels, _rect.top - _pixels, _rect.right + _pixels, _rect.bottom + _pixels};
}

// A stroke from one point to another.
void AddStroke(std::vector<OverlayVertex>& _vertices, const Point& _from, const Point& _to, float _thicknessPixels, std::uint32_t _color)
{
  const float alongX = _to.x - _from.x;
  const float alongY = _to.y - _from.y;
  const float length = std::sqrt(alongX * alongX + alongY * alongY);
  if (length <= 0.0f)
  {
    return;
  }
  const float acrossX = -alongY / length * _thicknessPixels * 0.5f;
  const float acrossY = alongX / length * _thicknessPixels * 0.5f;
  AddQuad(_vertices, {_from.x + acrossX, _from.y + acrossY}, {_to.x + acrossX, _to.y + acrossY}, {_to.x - acrossX, _to.y - acrossY},
          {_from.x - acrossX, _from.y - acrossY}, _color);
}

// The parts of the crosshair, each `_grownPixels` larger all round: once dark and larger, then once light, makes an outline.
void AddCrosshair(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, const CrosshairShape& _shape, float _grownPixels,
                  std::uint32_t _color)
{
  const float half = CROSSHAIR_THICKNESS_PIXELS * 0.5f * _layout.scale;
  const float inner = _shape.gapPixels * _layout.scale;
  const float outer = inner + _shape.lengthPixels * _layout.scale;
  const float x = _layout.centerX;
  const float y = _layout.centerY;
  AddRect(_vertices, Grown({x - outer, y - half, x - inner, y + half}, _grownPixels), _color);
  AddRect(_vertices, Grown({x + inner, y - half, x + outer, y + half}, _grownPixels), _color);
  AddRect(_vertices, Grown({x - half, y - outer, x + half, y - inner}, _grownPixels), _color);
  AddRect(_vertices, Grown({x - half, y + inner, x + half, y + outer}, _grownPixels), _color);
  if (_shape.dot)
  {
    const float dot = CROSSHAIR_DOT_PIXELS * 0.5f * _layout.scale;
    AddRect(_vertices, Grown({x - dot, y - dot, x + dot, y + dot}, _grownPixels), _color);
  }
}

void AddMarker(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, float _outerPixels, std::uint32_t _color)
{
  const float inner = MARKER_INNER_PIXELS * _layout.scale * DIAGONAL;
  const float outer = _outerPixels * _layout.scale * DIAGONAL;
  const float thickness = MARKER_THICKNESS_PIXELS * _layout.scale;
  for (const Point& toward : {Point{1.0f, 1.0f}, Point{-1.0f, 1.0f}, Point{-1.0f, -1.0f}, Point{1.0f, -1.0f}})
  {
    AddStroke(_vertices, {_layout.centerX + toward.x * inner, _layout.centerY + toward.y * inner},
              {_layout.centerX + toward.x * outer, _layout.centerY + toward.y * outer}, thickness, _color);
  }
}

// A bar: a dark back a little larger than the bar, and over it the part that is left, from the left.
void AddBar(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, const HudRect& _bar, float _fraction, std::uint32_t _color)
{
  AddRect(_vertices, Grown(_bar, BAR_BORDER_PIXELS * _layout.scale), HUD_BAR_BACK_COLOR);
  AddRect(_vertices, {_bar.left, _bar.top, _bar.left + (_bar.right - _bar.left) * _fraction, _bar.bottom}, _color);
}

// The dark plate a row of marks lies on, so that it reads against the sky.
void AddRowBack(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, float _left, float _right, float _rowY, float _reachPixels)
{
  const float reach = _reachPixels * _layout.scale;
  AddRect(_vertices, Grown({_left, _rowY - reach, _right, _rowY + reach}, ROW_BORDER_PIXELS * _layout.scale), HUD_BAR_BACK_COLOR);
}

// The wave as a tally in the middle of the top: blocks for fives, then bars for ones.
void AddWave(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, std::uint32_t _wave)
{
  const Tally tally = TallyOf(_wave);
  const std::uint32_t marks = tally.fives + tally.ones;
  if (marks == 0)
  {
    return;
  }
  const float gap = MARK_GAP_PIXELS * _layout.scale;
  const float five = WAVE_FIVE_WIDTH_PIXELS * _layout.scale;
  const float one = WAVE_ONE_WIDTH_PIXELS * _layout.scale;
  const float half = WAVE_MARK_HEIGHT_PIXELS * 0.5f * _layout.scale;
  const float width = static_cast<float>(tally.fives) * five + static_cast<float>(tally.ones) * one + static_cast<float>(marks - 1) * gap;
  float left = std::floor(_layout.centerX - width * 0.5f);
  AddRowBack(_vertices, _layout, left, left + width, _layout.waveRowY, WAVE_MARK_HEIGHT_PIXELS * 0.5f);
  for (std::uint32_t mark = 0; mark < marks; ++mark)
  {
    const float markWidth = mark < tally.fives ? five : one;
    AddRect(_vertices, {left, _layout.waveRowY - half, left + markWidth, _layout.waveRowY + half}, HUD_WAVE_COLOR);
    left += markWidth + gap;
  }
}

// The soldiers of the wave still standing, one mark each, in the middle below the wave.
void AddSoldiers(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, std::uint32_t _soldiers)
{
  const std::uint32_t marks = std::min(_soldiers, MAX_SOLDIER_MARKS);
  if (marks == 0)
  {
    return;
  }
  const float reach = SOLDIER_MARK_REACH_PIXELS * _layout.scale;
  const float pitch = reach * 2.0f + MARK_GAP_PIXELS * _layout.scale;
  const float width = static_cast<float>(marks - 1) * pitch + reach * 2.0f;
  const float left = std::floor(_layout.centerX - width * 0.5f);
  const float y = _layout.soldierRowY;
  AddRowBack(_vertices, _layout, left, left + width, y, SOLDIER_MARK_REACH_PIXELS);
  for (std::uint32_t mark = 0; mark < marks; ++mark)
  {
    const float x = left + reach + static_cast<float>(mark) * pitch;
    AddQuad(_vertices, {x, y - reach}, {x + reach, y}, {x, y + reach}, {x - reach, y}, HUD_SOLDIER_COLOR);
  }
}

// The player's deaths as a tally of crosses, ending at the right of the top.
void AddDeaths(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, std::uint32_t _deaths)
{
  const Tally tally = TallyOf(_deaths);
  const std::uint32_t marks = tally.fives + tally.ones;
  if (marks == 0)
  {
    return;
  }
  const float gap = MARK_GAP_PIXELS * _layout.scale;
  const float five = DEATH_FIVE_REACH_PIXELS * _layout.scale;
  const float one = DEATH_ONE_REACH_PIXELS * _layout.scale;
  const float thickness = DEATH_THICKNESS_PIXELS * _layout.scale;
  const float width =
    (static_cast<float>(tally.fives) * five + static_cast<float>(tally.ones) * one) * 2.0f + static_cast<float>(marks - 1) * gap;
  float left = _layout.deathRowRight - width;
  const float y = _layout.deathRowY;
  AddRowBack(_vertices, _layout, left, left + width, y, DEATH_FIVE_REACH_PIXELS);
  for (std::uint32_t mark = 0; mark < marks; ++mark)
  {
    const float reach = mark < tally.fives ? five : one;
    const float x = left + reach;
    AddStroke(_vertices, {x - reach, y - reach}, {x + reach, y + reach}, thickness, HUD_DEATH_COLOR);
    AddStroke(_vertices, {x - reach, y + reach}, {x + reach, y - reach}, thickness, HUD_DEATH_COLOR);
    left += reach * 2.0f + gap;
  }
}

[[nodiscard]] float FractionOf(float _points, float _fullPoints) noexcept
{
  return std::clamp(_points / _fullPoints, 0.0f, 1.0f);
}

[[nodiscard]] std::uint8_t TicksOf(HitMarker _marker) noexcept
{
  switch (_marker)
  {
  case HitMarker::None:
    return 0;
  case HitMarker::Hit:
  case HitMarker::HeadHit:
    return HIT_MARKER_TICKS;
  case HitMarker::ShieldBroke:
    return SHIELD_BROKE_MARKER_TICKS;
  case HitMarker::Kill:
    return KILL_MARKER_TICKS;
  }
  return 0;
}

[[nodiscard]] std::uint32_t ColorOf(HitMarker _marker) noexcept
{
  switch (_marker)
  {
  case HitMarker::None:
  case HitMarker::Hit:
    return HUD_HIT_COLOR;
  case HitMarker::HeadHit:
    return HUD_HEAD_HIT_COLOR;
  case HitMarker::ShieldBroke:
    return HUD_SHIELD_BROKE_COLOR;
  case HitMarker::Kill:
    return HUD_KILL_COLOR;
  }
  return HUD_HIT_COLOR;
}

// What an event says of a shot of the player's, if it was one that landed on someone else.
[[nodiscard]] HitMarker MarkerOf(const CombatEvent& _event, SoldierId _own) noexcept
{
  if (_event.source != _own || _event.target == _own)
  {
    return HitMarker::None;
  }
  switch (_event.kind)
  {
  case CombatEventKind::Fired:
    return HitMarker::None;
  case CombatEventKind::Hit:
    return _event.toHead ? HitMarker::HeadHit : HitMarker::Hit;
  case CombatEventKind::ShieldBroke:
    return HitMarker::ShieldBroke;
  case CombatEventKind::Killed:
    return HitMarker::Kill;
  }
  return HitMarker::None;
}

// How much is left of something that lasts `_ticks` and has `_ticksLeft` of them to go as of the last step.
[[nodiscard]] float ShareLeft(std::uint8_t _ticksLeft, std::uint8_t _ticks, float _stepFraction) noexcept
{
  if (_ticks == 0)
  {
    return 0.0f;
  }
  return std::clamp((static_cast<float>(_ticksLeft) - std::clamp(_stepFraction, 0.0f, 1.0f)) / static_cast<float>(_ticks), 0.0f, 1.0f);
}

} // namespace

HudLayout LayOutHud(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  const float width = static_cast<float>(_widthPixels);
  const float height = static_cast<float>(_heightPixels);

  HudLayout layout;
  layout.scale = std::max(height / DESIGN_HEIGHT_PIXELS, SMALLEST_SCALE);
  // On a whole pixel, so that the crosshair's edges are sharp.
  layout.centerX = std::floor(width * 0.5f);
  layout.centerY = std::floor(height * 0.5f);

  const float barWidth = std::min(BAR_WIDTH_PIXELS * layout.scale, width * WIDEST_BAR_SHARE);
  const float left = std::floor((width - barWidth) * 0.5f);
  const float platingBottom = height - BAR_BOTTOM_MARGIN_PIXELS * layout.scale;
  const float platingTop = platingBottom - PLATING_BAR_HEIGHT_PIXELS * layout.scale;
  const float shieldBottom = platingTop - BAR_GAP_PIXELS * layout.scale;
  const float shieldTop = shieldBottom - SHIELD_BAR_HEIGHT_PIXELS * layout.scale;
  layout.shieldBar = {left, shieldTop, left + barWidth, shieldBottom};
  layout.platingBar = {left, platingTop, left + barWidth, platingBottom};

  layout.waveRowY = std::floor(STANDING_TOP_MARGIN_PIXELS * layout.scale);
  layout.soldierRowY = layout.waveRowY + std::floor(STANDING_ROW_GAP_PIXELS * layout.scale);
  layout.deathRowY = layout.waveRowY;
  layout.deathRowRight = std::floor(width - STANDING_SIDE_MARGIN_PIXELS * layout.scale);
  return layout;
}

void Hud::Step(const Vitals& _ownVitals, std::span<const CombatEvent> _events, SoldierId _own, WeaponKind _weapon) noexcept
{
  // The MVP has the light frame and no other, so a full bar is the light frame's.
  m_shieldFraction = FractionOf(_ownVitals.shieldPoints, LIGHT_SHIELD_POINTS);
  m_platingFraction = FractionOf(_ownVitals.platingPoints, LIGHT_PLATING_POINTS);
  m_weapon = _weapon;

  if (m_markerTicksLeft > 0)
  {
    --m_markerTicksLeft;
  }
  if (m_markerTicksLeft == 0)
  {
    m_marker = HitMarker::None;
  }
  if (m_shieldFlashTicksLeft > 0)
  {
    --m_shieldFlashTicksLeft;
  }

  // One shot can hit, break a shield and kill in the same step: the mark is the most that happened.
  HitMarker most = HitMarker::None;
  for (const CombatEvent& event : _events)
  {
    most = std::max(most, MarkerOf(event, _own));
    if (event.kind == CombatEventKind::ShieldBroke && event.target == _own)
    {
      m_shieldFlashTicksLeft = SHIELD_FLASH_TICKS;
    }
  }
  // A new mark takes the place of the one showing, whatever that was: it is the newer news.
  if (most != HitMarker::None)
  {
    m_marker = most;
    m_markerTicksLeft = TicksOf(most);
  }
}

void Hud::Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, float _stepFraction,
                std::vector<Neuron::OverlayVertex>& _outVertices) const
{
  _outVertices.clear();
  if (_widthPixels == 0 || _heightPixels == 0)
  {
    return;
  }
  const HudLayout layout = LayOutHud(_widthPixels, _heightPixels);

  AddBar(_outVertices, layout, layout.shieldBar, m_shieldFraction, HUD_SHIELD_COLOR);
  const float flash = ShareLeft(m_shieldFlashTicksLeft, SHIELD_FLASH_TICKS, _stepFraction);
  if (flash > 0.0f)
  {
    AddRect(_outVertices, Grown(layout.shieldBar, BAR_BORDER_PIXELS * layout.scale), Faded(HUD_SHIELD_FLASH_COLOR, flash));
  }
  AddBar(_outVertices, layout, layout.platingBar, m_platingFraction, HUD_PLATING_COLOR);

  AddWave(_outVertices, layout, m_standing.wave);
  AddSoldiers(_outVertices, layout, m_standing.soldiers);
  AddDeaths(_outVertices, layout, m_standing.playerDeaths);

  // A dead soldier aims at nothing. The bars stay, empty, until the player is back.
  if (m_platingFraction <= 0.0f)
  {
    return;
  }
  const CrosshairShape& shape = m_weapon == WeaponKind::PulseRifle ? PULSE_RIFLE_CROSSHAIR : AUTORIFLE_CROSSHAIR;
  AddCrosshair(_outVertices, layout, shape, OUTLINE_PIXELS * layout.scale, HUD_OUTLINE_COLOR);
  AddCrosshair(_outVertices, layout, shape, 0.0f, m_isAimBlocked ? HUD_CROSSHAIR_BLOCKED_COLOR : HUD_CROSSHAIR_COLOR);

  const float marker = ShareLeft(m_markerTicksLeft, TicksOf(m_marker), _stepFraction);
  if (marker > 0.0f)
  {
    const float outerPixels = m_marker == HitMarker::Kill ? KILL_MARKER_OUTER_PIXELS : MARKER_OUTER_PIXELS;
    AddMarker(_outVertices, layout, outerPixels, Faded(ColorOf(m_marker), marker));
  }
}

} // namespace Game
