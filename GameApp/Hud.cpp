#include "pch.h"

#include "Hud.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <string_view>

namespace Game
{

namespace
{

using Neuron::OverlayVertex;

// Sizes in pixels of a picture 1080 high. LayOutHud scales them to the picture there is.
constexpr float DESIGN_HEIGHT_PIXELS = 1080.0f;
constexpr float SMALLEST_SCALE = 0.5f;

// A picture narrower than this for its height shrinks the HUD, so that its top corners keep clear of the order between them.
constexpr float DESIGN_LEAST_WIDTH_PIXELS = 1500.0f;
constexpr float WIDEST_CORNERS = 16.0f / 9.0f;

// The soldier at the top left: the portrait, and a plate with three rows to the right of it. All from the HUD's left corner.
constexpr float PORTRAIT_X_PIXELS = 82.0f;
constexpr float PORTRAIT_Y_PIXELS = 76.0f;
constexpr float PORTRAIT_REACH_PIXELS = 62.0f;
constexpr float PORTRAIT_ICON_PIXELS = 110.0f;
constexpr HudRect VITALS_PLATE{.left = 114.0f, .top = 24.0f, .right = 500.0f, .bottom = 128.0f};
constexpr float VITALS_CUT_PIXELS = 20.0f;
constexpr float ROW_ICON_X_PIXELS = 161.0f;
constexpr float ROW_ICON_PIXELS = 22.0f;
constexpr float BAR_LEFT_PIXELS = 180.0f;
constexpr float BAR_WIDTH_PIXELS = 260.0f;
constexpr float BAR_HEIGHT_PIXELS = 16.0f;
constexpr float SHIELD_BAR_TOP_PIXELS = 38.0f;
constexpr float PLATING_BAR_TOP_PIXELS = 67.0f;
constexpr float ENERGY_BAR_TOP_PIXELS = 99.0f;
constexpr float ENERGY_BAR_HEIGHT_PIXELS = 10.0f;
constexpr float ENERGY_PIECE_GAP_PIXELS = 4.0f;
constexpr float NUMBER_RIGHT_PIXELS = 490.0f;
constexpr float NUMBER_CELL_PIXELS = 2.0f;
constexpr float FLASH_BORDER_PIXELS = 3.0f;
// The energy bar is in as many pieces as there are dashes in it: a bright piece is a dash there is energy for.
constexpr std::uint32_t ENERGY_PIECES = static_cast<std::uint32_t>(LIGHT_ENERGY_POINTS / DASH_ENERGY_POINTS);
constexpr float FILLING_OPACITY = 0.45f;
constexpr std::uint32_t PORTRAIT_ARMOR_COLOR = Neuron::PackColor(156, 232, 88, 255);
constexpr std::uint32_t PORTRAIT_VISOR_COLOR = Neuron::PackColor(255, 200, 80, 255);

// The slots at the bottom: the two weapons, a gap, and the three modules.
constexpr std::uint32_t WEAPON_SLOTS = 2;
constexpr std::uint32_t MODULE_SLOTS = 3;
constexpr float SLOT_PITCH_PIXELS = 100.0f;
constexpr float SLOT_WIDTH_PIXELS = 96.0f;
constexpr float SLOT_GAP_PIXELS = 8.0f; // more between a weapon and a module
constexpr float SLOTS_WIDTH_PIXELS = 508.0f;
constexpr float SLOT_HEIGHT_PIXELS = 84.0f;
constexpr float SLOT_IN_HAND_HEIGHT_PIXELS = 96.0f;
constexpr float SLOT_CUT_PIXELS = 14.0f;
constexpr float SLOT_ICON_PIXELS = 58.0f;
constexpr float GOOD_AGAINST_ICON_PIXELS = 20.0f;
constexpr float NOT_IN_HAND_OPACITY = 0.5f;
constexpr float NOT_READY_OPACITY = 0.3f;

// Where a hit came from: an arrowhead of two halves this far around the crosshair.
constexpr float WEDGE_TIP_PIXELS = 150.0f;
constexpr float WEDGE_NOTCH_PIXELS = 130.0f;
constexpr float WEDGE_WING_OUTER_PIXELS = 128.0f;
constexpr float WEDGE_WING_INNER_PIXELS = 114.0f;
constexpr float WEDGE_WING_RADIANS = 0.2618f;
constexpr float WEDGE_SHADED_HALF = 0.75f; // the half turned from the light

// What is left of whoever was hit last.
constexpr float TARGET_BELOW_CENTER_PIXELS = 44.0f;
constexpr float TARGET_WIDTH_PIXELS = 100.0f;
constexpr float TARGET_BAR_PIXELS = 6.0f;
constexpr float TARGET_BAR_GAP_PIXELS = 2.0f;
constexpr float TARGET_BORDER_PIXELS = 3.0f;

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

// Two triangles over four corners given in order around the shape.
void AddQuad(std::vector<OverlayVertex>& _vertices, const HudPoint& _a, const HudPoint& _b, const HudPoint& _c, const HudPoint& _d,
             std::uint32_t _color)
{
  _vertices.push_back({_a.x, _a.y, _color});
  _vertices.push_back({_b.x, _b.y, _color});
  _vertices.push_back({_c.x, _c.y, _color});
  _vertices.push_back({_a.x, _a.y, _color});
  _vertices.push_back({_c.x, _c.y, _color});
  _vertices.push_back({_d.x, _d.y, _color});
}

[[nodiscard]] HudRect Grown(const HudRect& _rect, float _pixels) noexcept
{
  return {_rect.left - _pixels, _rect.top - _pixels, _rect.right + _pixels, _rect.bottom + _pixels};
}

// A stroke from one point to another.
void AddStroke(std::vector<OverlayVertex>& _vertices, const HudPoint& _from, const HudPoint& _to, float _thicknessPixels,
               std::uint32_t _color)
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
  AddOverlayRect(_vertices, Grown({x - outer, y - half, x - inner, y + half}, _grownPixels), _color);
  AddOverlayRect(_vertices, Grown({x + inner, y - half, x + outer, y + half}, _grownPixels), _color);
  AddOverlayRect(_vertices, Grown({x - half, y - outer, x + half, y - inner}, _grownPixels), _color);
  AddOverlayRect(_vertices, Grown({x - half, y + inner, x + half, y + outer}, _grownPixels), _color);
  if (_shape.dot)
  {
    const float dot = CROSSHAIR_DOT_PIXELS * 0.5f * _layout.scale;
    AddOverlayRect(_vertices, Grown({x - dot, y - dot, x + dot, y + dot}, _grownPixels), _color);
  }
}

void AddMarker(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, float _outerPixels, std::uint32_t _color)
{
  const float inner = MARKER_INNER_PIXELS * _layout.scale * DIAGONAL;
  const float outer = _outerPixels * _layout.scale * DIAGONAL;
  const float thickness = MARKER_THICKNESS_PIXELS * _layout.scale;
  for (const HudPoint& toward : {HudPoint{1.0f, 1.0f}, HudPoint{-1.0f, 1.0f}, HudPoint{-1.0f, -1.0f}, HudPoint{1.0f, -1.0f}})
  {
    AddStroke(_vertices, {_layout.centerX + toward.x * inner, _layout.centerY + toward.y * inner},
              {_layout.centerX + toward.x * outer, _layout.centerY + toward.y * outer}, thickness, _color);
  }
}

// The dark plate a row of marks lies on, so that it reads against the sky.
void AddRowBack(std::vector<OverlayVertex>& _vertices, const HudLayout& _layout, float _left, float _right, float _rowY, float _reachPixels)
{
  const float reach = _reachPixels * _layout.scale;
  AddOverlayRect(_vertices, Grown({_left, _rowY - reach, _right, _rowY + reach}, ROW_BORDER_PIXELS * _layout.scale), HUD_BAR_BACK_COLOR);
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
    AddOverlayRect(_vertices, {left, _layout.waveRowY - half, left + markWidth, _layout.waveRowY + half}, HUD_WAVE_COLOR);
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
  layout.scale = std::max(std::min(height / DESIGN_HEIGHT_PIXELS, width / DESIGN_LEAST_WIDTH_PIXELS), SMALLEST_SCALE);
  // On a whole pixel, so that the crosshair's edges are sharp.
  layout.centerX = std::floor(width * 0.5f);
  layout.centerY = std::floor(height * 0.5f);
  const float halfWidth = std::floor(std::min(width, height * WIDEST_CORNERS) * 0.5f);
  layout.left = layout.centerX - halfWidth;
  layout.right = layout.centerX + halfWidth;
  layout.bottom = height;

  const auto barAt = [&layout](float _topPixels)
  {
    const float left = std::round(layout.left + BAR_LEFT_PIXELS * layout.scale);
    const float top = std::round(_topPixels * layout.scale);
    return HudRect{left, top, left + std::round(BAR_WIDTH_PIXELS * layout.scale), top + std::round(BAR_HEIGHT_PIXELS * layout.scale)};
  };
  layout.shieldBar = barAt(SHIELD_BAR_TOP_PIXELS);
  layout.platingBar = barAt(PLATING_BAR_TOP_PIXELS);

  layout.waveRowY = std::floor(STANDING_TOP_MARGIN_PIXELS * layout.scale);
  layout.soldierRowY = layout.waveRowY + std::floor(STANDING_ROW_GAP_PIXELS * layout.scale);
  layout.deathRowY = layout.waveRowY;
  layout.deathRowRight = std::floor(layout.right - STANDING_SIDE_MARGIN_PIXELS * layout.scale);
  return layout;
}

void Hud::Step(const Vitals& _ownVitals, std::span<const CombatEvent> _events, SoldierId _own, WeaponKind _weapon) noexcept
{
  // The MVP has the light frame and no other, so a full bar is the light frame's.
  m_shieldFraction = FractionOf(_ownVitals.shieldPoints, LIGHT_SHIELD_POINTS);
  m_platingFraction = FractionOf(_ownVitals.platingPoints, LIGHT_PLATING_POINTS);
  m_vitals = _ownVitals;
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
  if (m_targetTicksLeft > 0)
  {
    --m_targetTicksLeft;
  }
  for (Wedge& wedge : m_wedges)
  {
    if (wedge.ticksLeft > 0)
    {
      --wedge.ticksLeft;
    }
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
    if (event.kind == CombatEventKind::Hit && event.target == _own && event.source != _own)
    {
      PointAt(event);
    }
    if (event.kind == CombatEventKind::Hit && event.source == _own && event.target != _own)
    {
      if (event.target != m_target)
      {
        m_targetLeft = {}; // nothing is known of it until FollowTarget finds it
      }
      m_target = event.target;
      m_targetTicksLeft = TARGET_TICKS;
    }
  }
  // A new mark takes the place of the one showing, whatever that was: it is the newer news.
  if (most != HitMarker::None)
  {
    m_marker = most;
    m_markerTicksLeft = TicksOf(most);
  }
}

void Hud::PointAt(const CombatEvent& _hit) noexcept
{
  // Whoever is pointed at already is pointed at anew. Otherwise the wedge that has been there longest makes room.
  Wedge* place = &m_wedges.front();
  for (Wedge& wedge : m_wedges)
  {
    if (wedge.ticksLeft > 0 && wedge.source == _hit.source)
    {
      place = &wedge;
      break;
    }
    if (wedge.ticksLeft < place->ticksLeft)
    {
      place = &wedge;
    }
  }
  // The shot travels away from whoever fired it.
  *place = {.source = _hit.source,
            .ticksLeft = WEDGE_TICKS,
            .onShield = _hit.onShield,
            .bearingRadians = std::atan2(-_hit.direction.x, -_hit.direction.z)};
}

void Hud::FollowTarget(std::span<const SoldierView> _others)
{
  for (const SoldierView& other : _others)
  {
    const auto seen = std::ranges::find(m_seen, other.id, &SeenSoldier::id);
    if (other.platingPoints <= 0.0f)
    {
      // Dead. The body may stand again as a stronger or a weaker one, so what it was is forgotten.
      if (seen != m_seen.end())
      {
        m_seen.erase(seen);
      }
      if (other.id == m_target)
      {
        m_targetLeft.shieldFraction = 0.0f;
        m_targetLeft.platingFraction = 0.0f;
      }
      continue;
    }
    SeenSoldier& full = seen != m_seen.end() ? *seen : m_seen.emplace_back(SeenSoldier{.id = other.id});
    full.fullShieldPoints = std::max(full.fullShieldPoints, other.shieldPoints);
    full.fullPlatingPoints = std::max(full.fullPlatingPoints, other.platingPoints);
    if (other.id == m_target)
    {
      m_targetLeft = {.shieldFraction = full.fullShieldPoints > 0.0f ? other.shieldPoints / full.fullShieldPoints : 0.0f,
                      .platingFraction = other.platingPoints / full.fullPlatingPoints,
                      .hasShield = full.fullShieldPoints > 0.0f};
    }
  }
}

std::size_t Hud::WedgesShown() const noexcept
{
  return static_cast<std::size_t>(std::ranges::count_if(m_wedges, [](const Wedge& _wedge) { return _wedge.ticksLeft > 0; }));
}

std::optional<Hud::TargetLeft> Hud::Target() const noexcept
{
  return m_targetTicksLeft > 0 ? std::optional<TargetLeft>(m_targetLeft) : std::nullopt;
}

void Hud::AddVitals(HudPainter& _painter, const HudLayout& _layout, float _stepFraction) const
{
  const float scale = _layout.scale;
  const auto x = [&_layout](float _pixels) { return std::round(_layout.left + _pixels * _layout.scale); };
  const auto y = [scale](float _pixels) { return std::round(_pixels * scale); };

  const HudRect plate{x(VITALS_PLATE.left), y(VITALS_PLATE.top), x(VITALS_PLATE.right), y(VITALS_PLATE.bottom)};
  const float cut = VITALS_CUT_PIXELS * scale;
  const std::array<HudPoint, 5> corners{{{plate.left, plate.top},
                                         {plate.right - cut, plate.top},
                                         {plate.right, plate.top + cut},
                                         {plate.right, plate.bottom},
                                         {plate.left, plate.bottom}}};
  _painter.Plate(corners, {.opacity = 0.88f});

  const auto addRow = [&](HudIcon _icon, const HudRect& _bar, float _fraction, float _points, std::uint32_t _color)
  {
    const float middle = (_bar.top + _bar.bottom) * 0.5f;
    _painter.Icon(_icon, {x(ROW_ICON_X_PIXELS), middle}, ROW_ICON_PIXELS * scale, _color);
    _painter.Rect(_bar, HUD_BAR_BACK_COLOR);
    _painter.Rect({_bar.left, _bar.top, _bar.left + (_bar.right - _bar.left) * _fraction, _bar.bottom}, _color);
    // Rounded up, so that zero means none.
    _painter.RightText(std::to_string(std::lround(std::ceil(std::max(_points, 0.0f)))), x(NUMBER_RIGHT_PIXELS), middle - 7.0f * scale,
                       NUMBER_CELL_PIXELS, HUD_PALE_COLOR);
  };
  addRow(HudIcon::Shield, _layout.shieldBar, m_shieldFraction, m_vitals.shieldPoints, HUD_SHIELD_COLOR);
  const float flash = ShareLeft(m_shieldFlashTicksLeft, SHIELD_FLASH_TICKS, _stepFraction);
  if (flash > 0.0f)
  {
    _painter.Rect(Grown(_layout.shieldBar, std::round(FLASH_BORDER_PIXELS * scale)), WithAlpha(HUD_SHIELD_FLASH_COLOR, flash));
  }
  addRow(HudIcon::Plating, _layout.platingBar, m_platingFraction, m_vitals.platingPoints, HUD_PLATING_COLOR);

  const float energyTop = y(ENERGY_BAR_TOP_PIXELS);
  const float energyBottom = energyTop + std::round(ENERGY_BAR_HEIGHT_PIXELS * scale);
  _painter.Icon(HudIcon::Energy, {x(ROW_ICON_X_PIXELS), (energyTop + energyBottom) * 0.5f}, ROW_ICON_PIXELS * scale, HUD_PALE_COLOR);
  const float gap = std::round(ENERGY_PIECE_GAP_PIXELS * scale);
  const float left = _layout.shieldBar.left;
  const float pieceWidth =
    (_layout.shieldBar.right - left - gap * static_cast<float>(ENERGY_PIECES - 1)) / static_cast<float>(ENERGY_PIECES);
  for (std::uint32_t piece = 0; piece < ENERGY_PIECES; ++piece)
  {
    const float pieceLeft = left + static_cast<float>(piece) * (pieceWidth + gap);
    const float fill = std::clamp(m_energyPoints / DASH_ENERGY_POINTS - static_cast<float>(piece), 0.0f, 1.0f);
    _painter.Rect({pieceLeft, energyTop, pieceLeft + pieceWidth, energyBottom}, WithAlpha(HUD_INK_COLOR, 0.75f));
    _painter.Rect({pieceLeft, energyTop, pieceLeft + pieceWidth * fill, energyBottom},
                  WithAlpha(HUD_PALE_COLOR, fill >= 1.0f ? 1.0f : FILLING_OPACITY));
  }
  // Rounded down, so that 40 means a dash.
  _painter.RightText(std::to_string(std::lround(std::floor(std::max(m_energyPoints, 0.0f)))), x(NUMBER_RIGHT_PIXELS),
                     (energyTop + energyBottom) * 0.5f - 7.0f * scale, NUMBER_CELL_PIXELS, HUD_PALE_COLOR);

  const HudPoint face{x(PORTRAIT_X_PIXELS), y(PORTRAIT_Y_PIXELS)};
  _painter.Octagon(face, PORTRAIT_REACH_PIXELS * scale, WithAlpha(HUD_INK_COLOR, 0.8f));
  _painter.Octagon(face, (PORTRAIT_REACH_PIXELS - 2.0f) * scale, HUD_LIT_COLOR);
  _painter.Octagon(face, (PORTRAIT_REACH_PIXELS - 5.0f) * scale, HUD_DEEP_COLOR);
  _painter.Icon(HudIcon::PortraitArmor, face, PORTRAIT_ICON_PIXELS * scale, PORTRAIT_ARMOR_COLOR);
  _painter.Icon(HudIcon::PortraitVisor, face, PORTRAIT_ICON_PIXELS * scale, PORTRAIT_VISOR_COLOR);
}

void Hud::AddSlots(HudPainter& _painter, const HudLayout& _layout) const
{
  // What is in a module's slot, and how much of what it needs is there: it can be used at one.
  struct ModuleSlot
  {
    HudIcon icon;
    std::string_view key;
    float ready;
  };
  std::array<ModuleSlot, MODULE_SLOTS> owned{};
  std::uint32_t ownedCount = 0;
  owned[ownedCount++] = {.icon = HudIcon::Dash, .key = "Q", .ready = m_energyPoints / DASH_ENERGY_POINTS};
  if (Owns(m_modules, ModuleKind::Overcharge))
  {
    owned[ownedCount++] = {.icon = HudIcon::Overcharge,
                           .key = "R",
                           .ready =
                             1.0f - static_cast<float>(m_vitals.overchargeTicksLeft) / static_cast<float>(OVERCHARGE_COOLDOWN_TICKS)};
  }
  if (Owns(m_modules, ModuleKind::JumpJet))
  {
    owned[ownedCount++] = {.icon = HudIcon::JumpJet, .key = "F", .ready = m_energyPoints / JUMP_JET_ENERGY_POINTS};
  }

  const float scale = _layout.scale;
  // The outline of the plates ends where the picture does.
  const float bottom = _layout.bottom - PlateOutlinePixels(scale);
  for (std::uint32_t slot = 0; slot < WEAPON_SLOTS + MODULE_SLOTS; ++slot)
  {
    const bool isWeapon = slot < WEAPON_SLOTS;
    const auto weapon = slot == 0 ? WeaponKind::PulseRifle : WeaponKind::Autorifle;
    const bool isInHand = isWeapon && weapon == m_weapon;
    const bool isEmpty = !isWeapon && slot - WEAPON_SLOTS >= ownedCount;
    const float leftPixels = static_cast<float>(slot) * SLOT_PITCH_PIXELS + (isWeapon ? 0.0f : SLOT_GAP_PIXELS) - SLOTS_WIDTH_PIXELS * 0.5f;
    const float left = std::round(_layout.centerX + leftPixels * scale);
    const float right = left + std::round(SLOT_WIDTH_PIXELS * scale);
    const float top = bottom - std::round((isInHand ? SLOT_IN_HAND_HEIGHT_PIXELS : SLOT_HEIGHT_PIXELS) * scale);
    // Only the outer corners of the row are cut.
    const float cut = SLOT_CUT_PIXELS * scale;
    const float leftCut = slot == 0 ? cut : 0.0f;
    const float rightCut = slot == WEAPON_SLOTS + MODULE_SLOTS - 1 ? cut : 0.0f;
    const std::array<HudPoint, 6> corners{
      {{left + leftCut, top}, {right - rightCut, top}, {right, top + rightCut}, {right, bottom}, {left, bottom}, {left, top + leftCut}}};
    _painter.Plate(corners, {.opacity = isInHand ? 0.88f : (isEmpty ? 0.42f : 0.74f),
                             .edgeColor = isInHand ? HUD_PALE_COLOR : HUD_LIT_COLOR,
                             .edgePixels = isInHand ? 4.0f : 2.0f});
    if (isEmpty)
    {
      continue;
    }
    const float iconY = top + 50.0f * scale;
    const float textTop = top + 12.0f * scale;
    if (isWeapon)
    {
      const float opacity = isInHand ? 1.0f : NOT_IN_HAND_OPACITY;
      const bool isPulse = weapon == WeaponKind::PulseRifle;
      _painter.Icon(isPulse ? HudIcon::PulseRifle : HudIcon::Autorifle, {left + 44.0f * scale, iconY}, SLOT_ICON_PIXELS * scale,
                    WithAlpha(HUD_PALE_COLOR, opacity));
      _painter.RightText(isPulse ? "1" : "2", left + 84.0f * scale, textTop, NUMBER_CELL_PIXELS, WithAlpha(HUD_PALE_COLOR, opacity));
      // What it is good against.
      _painter.Icon(isPulse ? HudIcon::Shield : HudIcon::Plating, {left + 80.0f * scale, top + 58.0f * scale},
                    GOOD_AGAINST_ICON_PIXELS * scale, WithAlpha(isPulse ? HUD_SHIELD_COLOR : HUD_PLATING_COLOR, opacity));
      continue;
    }
    const ModuleSlot& module = owned[slot - WEAPON_SLOTS];
    const bool isReady = module.ready >= 1.0f;
    _painter.Icon(module.icon, {(left + right) * 0.5f, iconY}, SLOT_ICON_PIXELS * scale,
                  WithAlpha(HUD_PALE_COLOR, isReady ? 1.0f : NOT_READY_OPACITY));
    _painter.Text(module.key, left + 8.0f * scale, textTop, NUMBER_CELL_PIXELS, HUD_PALE_COLOR);
    if (!isReady)
    {
      const float lineLeft = left + std::round(4.0f * scale);
      const float lineRight = right - std::round(4.0f * scale);
      const float lineBottom = bottom - std::round(2.0f * scale);
      _painter.Rect({lineLeft, lineBottom - std::max(std::round(4.0f * scale), 1.0f),
                     lineLeft + (lineRight - lineLeft) * std::clamp(module.ready, 0.0f, 1.0f), lineBottom},
                    HUD_PALE_COLOR);
    }
  }
}

void Hud::AddWedges(HudPainter& _painter, const HudLayout& _layout, float _stepFraction, float _viewYawRadians) const
{
  for (const Wedge& wedge : m_wedges)
  {
    const float left = ShareLeft(wedge.ticksLeft, WEDGE_TICKS, _stepFraction);
    if (left <= 0.0f)
    {
      continue;
    }
    // Up is ahead, and to the right is a turn to the right.
    const float angle = wedge.bearingRadians - _viewYawRadians;
    const auto at = [&](float _pixels, float _turnRadians)
    {
      return HudPoint{_layout.centerX + std::sin(angle + _turnRadians) * _pixels * _layout.scale,
                      _layout.centerY - std::cos(angle + _turnRadians) * _pixels * _layout.scale};
    };
    for (const float side : {-1.0f, 1.0f})
    {
      const auto addHalf = [&](float _grownPixels, std::uint32_t _color)
      {
        const float wing = side * (WEDGE_WING_RADIANS + _grownPixels * 0.007f);
        const std::array<HudPoint, 4> corners{
          {at(WEDGE_TIP_PIXELS + _grownPixels * 1.5f, 0.0f), at(WEDGE_WING_OUTER_PIXELS - _grownPixels, wing),
           at(WEDGE_WING_INNER_PIXELS - _grownPixels, wing), at(WEDGE_NOTCH_PIXELS - _grownPixels, 0.0f)}};
        _painter.Polygon(corners, _color);
      };
      addHalf(2.0f, WithAlpha(HUD_INK_COLOR, 0.55f * left));
      addHalf(0.0f, WithAlpha(wedge.onShield ? HUD_SHIELD_COLOR : HUD_PLATING_COLOR, left * (side < 0.0f ? 1.0f : WEDGE_SHADED_HALF)));
    }
  }
}

void Hud::AddTarget(HudPainter& _painter, const HudLayout& _layout) const
{
  if (m_targetTicksLeft == 0)
  {
    return;
  }
  const float scale = _layout.scale;
  const float width = std::round(TARGET_WIDTH_PIXELS * scale);
  const float height = std::max(std::round(TARGET_BAR_PIXELS * scale), 1.0f);
  const float gap = std::max(std::round(TARGET_BAR_GAP_PIXELS * scale), 1.0f);
  const float left = std::floor(_layout.centerX - width * 0.5f);
  const float top = _layout.centerY + std::round(TARGET_BELOW_CENTER_PIXELS * scale);
  const float platingTop = top + height + gap;
  _painter.Rect(
    Grown({left, m_targetLeft.hasShield ? top : platingTop, left + width, platingTop + height}, std::round(TARGET_BORDER_PIXELS * scale)),
    WithAlpha(HUD_INK_COLOR, 0.6f));
  _painter.Rect({left, top, left + width * m_targetLeft.shieldFraction, top + height}, HUD_SHIELD_COLOR);
  _painter.Rect({left, platingTop, left + width * m_targetLeft.platingFraction, platingTop + height}, HUD_PLATING_COLOR);
}

void Hud::Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, float _stepFraction, float _viewYawRadians,
                std::vector<Neuron::OverlayVertex>& _outVertices) const
{
  _outVertices.clear();
  if (_widthPixels == 0 || _heightPixels == 0)
  {
    return;
  }
  const HudLayout layout = LayOutHud(_widthPixels, _heightPixels);
  HudPainter painter(_outVertices, layout.scale, m_hasIcons);

  AddVitals(painter, layout, _stepFraction);
  AddSlots(painter, layout);

  AddWave(_outVertices, layout, m_standing.wave);
  AddSoldiers(_outVertices, layout, m_standing.soldiers);
  AddDeaths(_outVertices, layout, m_standing.playerDeaths);

  // A dead soldier aims at nothing. The corners stay, with the bars empty, until the player is back.
  if (m_platingFraction <= 0.0f)
  {
    return;
  }
  AddWedges(painter, layout, _stepFraction, _viewYawRadians);
  AddTarget(painter, layout);

  const CrosshairShape& shape = m_weapon == WeaponKind::PulseRifle ? PULSE_RIFLE_CROSSHAIR : AUTORIFLE_CROSSHAIR;
  AddCrosshair(_outVertices, layout, shape, OUTLINE_PIXELS * layout.scale, HUD_OUTLINE_COLOR);
  AddCrosshair(_outVertices, layout, shape, 0.0f, m_isAimBlocked ? HUD_CROSSHAIR_BLOCKED_COLOR : HUD_CROSSHAIR_COLOR);

  const float marker = ShareLeft(m_markerTicksLeft, TicksOf(m_marker), _stepFraction);
  if (marker > 0.0f)
  {
    const float outerPixels = m_marker == HitMarker::Kill ? KILL_MARKER_OUTER_PIXELS : MARKER_OUTER_PIXELS;
    AddMarker(_outVertices, layout, outerPixels, WithAlpha(ColorOf(m_marker), marker));
  }
}

} // namespace Game
