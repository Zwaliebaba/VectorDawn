#include "pch.h"

#include "OrderGuide.h"

#include "Minimap.h"
#include "SiteKit.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <string_view>

using namespace DirectX;

namespace Game
{

namespace
{

// Sizes in pixels of a picture 1080 high, as the HUD's are.
constexpr float LARGE_CELL_PIXELS = 5.0f;
constexpr float LINE_CELL_PIXELS = 3.0f;
constexpr float SMALL_CELL_PIXELS = 2.0f;
constexpr float CUT_PIXELS = 10.0f;

constexpr float ORDER_TOP_PIXELS = 16.0f;
constexpr float ORDER_HEIGHT_PIXELS = 38.0f;
constexpr float STANDING_PITCH_PIXELS = 18.0f;
constexpr float STANDING_REACH_PIXELS = 7.0f;

constexpr float MONEY_LEFT_PIXELS = 32.0f;
constexpr float MONEY_TOP_PIXELS = 146.0f;
constexpr float MONEY_HEIGHT_PIXELS = 40.0f;

constexpr float BANNER_TOP_PIXELS = 236.0f;
constexpr float BANNER_HEIGHT_PIXELS = 68.0f;
constexpr float PAID_BANNER_HEIGHT_PIXELS = 100.0f;
constexpr float BANNER_SLANT_PIXELS = 18.0f;

constexpr float PROMPT_BELOW_CENTER_PIXELS = 96.0f;
constexpr float PROMPT_HEIGHT_PIXELS = 46.0f;

constexpr float MARK_REACH_PIXELS = 20.0f;
constexpr float MARK_RAISED_PIXELS = 46.0f; // the distance under the mark ends here
constexpr float MARK_MARGIN_PIXELS = 64.0f; // a mark for a place nearer to the edge of the picture than this is not shown
// The mark floats this far over the highest thing that stands there.
constexpr float MARK_ABOVE_METERS = 3.0f;
// Where an order sends somebody is a point this far over the ground there, about the height of a head.
constexpr float DESTINATION_ABOVE_GROUND_METERS = 2.0f;

constexpr std::string_view KIT_NAMES[] = {"RELAY", "DEPOT", "OUTPOST", "NEST", "PRINTER", "STATION"};

constexpr float GATE_TOP_PIXELS = 192.0f; // the plate with the trips, under the money
constexpr float GATE_HEIGHT_PIXELS = 30.0f;
// So near to the hub's gate the player is told what it does.
constexpr float GATE_PROMPT_METERS = 9.0f;
constexpr float CUT_BAR_PIXELS = 200.0f;

} // namespace

std::string SiteNameOf(const Arena& _arena, std::uint8_t _site)
{
  if (_site >= _arena.Sites().size())
  {
    return "SITE " + std::to_string(_site + 1);
  }
  const auto kit = static_cast<std::size_t>(_arena.Sites()[_site].kit);
  return std::string(kit < std::size(KIT_NAMES) ? KIT_NAMES[kit] : "SITE") + " " + std::to_string(_site + 1);
}

std::string TitleOf(const Arena& _arena, const OrderOffer& _offer)
{
  if (_offer.kind == OrderKind::Shutdown)
  {
    return "STOP THE PRINTER";
  }
  if (_offer.kind == OrderKind::Restart)
  {
    return "START THE GENERATORS";
  }
  if (_offer.kind == OrderKind::Recover)
  {
    return "RECOVER THE CASE AT " + SiteNameOf(_arena, _offer.site);
  }
  return "CLEAR " + SiteNameOf(_arena, _offer.site);
}

bool IsCarryingCase(const OrderBoard& _board) noexcept
{
  return _board.stage == OrderStage::Out && _board.active.kind == OrderKind::Recover && _board.caseState == CaseState::Carried;
}

bool XM_CALLCONV IsAtCase(const OrderBoard& _board, FXMVECTOR _feet) noexcept
{
  const bool lies = _board.caseState == CaseState::AtSite || _board.caseState == CaseState::Down;
  return _board.stage == OrderStage::Out && _board.active.kind == OrderKind::Recover && lies &&
         std::hypot(XMVectorGetX(_feet) - _board.caseXMeters, XMVectorGetZ(_feet) - _board.caseZMeters) <= CASE_REACH_METERS;
}

bool XM_CALLCONV IsAtTerminal(const Arena& _arena, FXMVECTOR _feet) noexcept
{
  return std::hypot(XMVectorGetX(_feet) - _arena.Hub().terminalXMeters, XMVectorGetZ(_feet) - _arena.Hub().terminalZMeters) <=
         TERMINAL_REACH_METERS;
}

std::size_t FeedsDoneOf(const OrderBoard& _board) noexcept
{
  return static_cast<std::size_t>(std::popcount(_board.feedsDone));
}

bool IsWayBackOpen(const OrderBoard& _board, SiteKitKind _kit) noexcept
{
  return _kit != SiteKitKind::Station || _board.active.kind != OrderKind::Restart || _board.stage != OrderStage::Out;
}

bool HasGate(const Arena& _arena) noexcept
{
  return _arena.Hub().gate.has_value() &&
         std::ranges::any_of(_arena.Sites(), [](const Arena::SiteDesc& _site)
                             { return IsOnIsland(_site.kit) && _site.gate.has_value() && !_site.feeds.empty(); });
}

std::optional<XMFLOAT3> DestinationOf(const Arena& _arena, const OrderBoard& _board) noexcept
{
  if (_board.stage == OrderStage::Out && _board.active.kind == OrderKind::Recover)
  {
    const Arena::HubDesc& hub = _arena.Hub();
    const float xMeters = IsCarryingCase(_board) ? hub.xMeters : _board.caseXMeters;
    const float zMeters = IsCarryingCase(_board) ? hub.zMeters : _board.caseZMeters;
    return XMFLOAT3{xMeters, _arena.GroundMeters(xMeters, zMeters) + DESTINATION_ABOVE_GROUND_METERS, zMeters};
  }
  if (_board.stage != OrderStage::None && _board.active.kind != OrderKind::Clear)
  {
    if (_board.active.site >= _arena.Sites().size())
    {
      return std::nullopt;
    }
    const Arena::SiteDesc& site = _arena.Sites()[_board.active.site];
    const auto over = [&_arena](float _xMeters, float _zMeters)
    { return XMFLOAT3{_xMeters, _arena.GroundMeters(_xMeters, _zMeters) + DESTINATION_ABOVE_GROUND_METERS, _zMeters}; };
    for (std::size_t index = 0; _board.stage == OrderStage::Out && index < site.feeds.size(); ++index)
    {
      if ((_board.feedsDone >> index & 1U) == 0)
      {
        return over(site.feeds[index].xMeters, site.feeds[index].zMeters);
      }
    }
    return site.gate.has_value() ? std::optional(over(site.gate->xMeters, site.gate->zMeters)) : std::nullopt;
  }
  if (_board.stage == OrderStage::Out && _board.active.site < _arena.Sites().size())
  {
    const Arena::SiteDesc& site = _arena.Sites()[_board.active.site];
    return XMFLOAT3{site.xMeters, site.padMeters + DESTINATION_ABOVE_GROUND_METERS, site.zMeters};
  }
  if (_board.stage == OrderStage::Homeward)
  {
    const Arena::HubDesc& hub = _arena.Hub();
    return XMFLOAT3{hub.xMeters, _arena.GroundMeters(hub.xMeters, hub.zMeters) + DESTINATION_ABOVE_GROUND_METERS, hub.zMeters};
  }
  return std::nullopt;
}

XMFLOAT3 MarkPlaceOver(const Arena& _arena, float _xMeters, float _zMeters, float _radiusMeters) noexcept
{
  XMFLOAT3 place{_xMeters, _arena.GroundMeters(_xMeters, _zMeters), _zMeters};
  for (const Box& block : _arena.Cover())
  {
    const float x = (block.min.x + block.max.x) * 0.5f;
    const float z = (block.min.z + block.max.z) * 0.5f;
    if (block.max.y > place.y && std::hypot(x - _xMeters, z - _zMeters) <= _radiusMeters)
    {
      place = {x, block.max.y, z};
    }
  }
  place.y += MARK_ABOVE_METERS;
  return place;
}

ScreenMark XM_CALLCONV PlaceScreenMark(FXMMATRIX _viewProjection, FXMVECTOR _world, std::uint32_t _widthPixels, std::uint32_t _heightPixels,
                                       float _marginPixels) noexcept
{
  const float width = static_cast<float>(_widthPixels);
  const float height = static_cast<float>(_heightPixels);
  const XMVECTOR clip = XMVector4Transform(XMVectorSetW(_world, 1.0f), _viewProjection);
  const float depth = XMVectorGetW(clip);
  const bool isAhead = depth > 1.0e-4f;
  // Across and up, from -1 to 1 over the picture for a point ahead. Behind the camera the division
  // would mirror the point through the middle, so there the side it is on is kept as it is.
  float across = XMVectorGetX(clip) / std::max(std::fabs(depth), 1.0e-4f);
  float up = XMVectorGetY(clip) / std::max(std::fabs(depth), 1.0e-4f);
  const float reach = std::max(std::fabs(across), std::fabs(up));
  if (!isAhead)
  {
    // What is behind is never in the picture: push it out to the edge on its side, or down when it is straight behind.
    if (reach < 1.0e-4f)
    {
      across = 0.0f;
      up = -1.0f;
    }
    else
    {
      across /= reach;
      up /= reach;
    }
  }
  ScreenMark mark;
  mark.xPixels = (across * 0.5f + 0.5f) * width;
  mark.yPixels = (0.5f - up * 0.5f) * height;
  const float marginX = std::min(_marginPixels, width * 0.5f);
  const float marginY = std::min(_marginPixels, height * 0.5f);
  const float heldX = std::clamp(mark.xPixels, marginX, width - marginX);
  const float heldY = std::clamp(mark.yPixels, marginY, height - marginY);
  mark.isInView = isAhead && heldX == mark.xPixels && heldY == mark.yPixels;
  mark.xPixels = heldX;
  mark.yPixels = heldY;
  return mark;
}

void OrderGuide::Step(const OrderBoard& _board) noexcept
{
  if (m_ticksLeft > 0)
  {
    --m_ticksLeft;
  }
  if (m_payTicksLeft > 0)
  {
    --m_payTicksLeft;
  }
  if (_board.completed != m_completed || _board.failed != m_failed)
  {
    // An order that was brought home has just paid, and the money is seen to arrive.
    m_payTicksLeft = _board.completed != m_completed && _board.lastEnding == OrderEnding::Completed ? PAY_COUNT_TICKS : std::uint16_t{0};
    m_ending = _board.lastEnding;
    m_ticksLeft = _board.lastEnding == OrderEnding::None ? 0 : ORDER_ENDING_TICKS;
    m_completed = _board.completed;
    m_failed = _board.failed;
  }
}

std::uint32_t OrderGuide::ShownMoney(const OrderBoard& _board) const noexcept
{
  // What is still to come is the share of the pay that the ticks left are of the whole count.
  const std::uint32_t pay = std::min<std::uint32_t>(_board.lastPay, _board.money);
  return _board.money - pay * m_payTicksLeft / PAY_COUNT_TICKS;
}

void OrderGuide::AddOrder(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena,
                          std::uint32_t _standing) const
{
  if (_board.stage == OrderStage::None)
  {
    return;
  }
  const float scale = _layout.scale;
  const bool isOut = _board.stage == OrderStage::Out;
  // What is carried from the order that was pressed on from is said with the order: it is what is at stake.
  const std::string carried = _board.carried > 0 ? "  +" + std::to_string(_board.carried) + " CARRIED" : std::string();
  const bool isIsland = _board.active.kind == OrderKind::Shutdown || _board.active.kind == OrderKind::Restart;
  std::string title = isOut ? TitleOf(_arena, _board.active) : std::string(isIsland ? "BACK TO THE GATE" : "RETURN TO THE HUB");
  // A Recover order says what to do with the case now (ADR-097).
  if (IsCarryingCase(_board))
  {
    title = "CARRY THE CASE TO THE HUB";
  }
  else if (isOut && _board.caseState == CaseState::Down)
  {
    title = "THE CASE IS DOWN: LIFT IT AND CARRY IT HOME";
  }
  if (isIsland && isOut && _board.active.site < _arena.Sites().size())
  {
    title += "  " + std::to_string(FeedsDoneOf(_board)) + " OF " + std::to_string(_arena.Sites()[_board.active.site].feeds.size()) +
             (_board.active.kind == OrderKind::Shutdown ? " CUT" : " RUN");
  }
  title += carried;
  // A mark for each of the garrison that still stands, and no word for it: they are the red ones.
  const std::uint32_t standing = isOut || isIsland ? _standing : 0;
  const std::string number = standing > MAX_STANDING_MARKS ? std::to_string(standing) : std::string();
  const std::uint32_t marks = number.empty() ? standing : 1;
  const float titleWidth = _painter.TextWidth(title, LINE_CELL_PIXELS);
  float width = 34.0f * scale + titleWidth;
  if (marks > 0)
  {
    width += (14.0f + static_cast<float>(marks) * STANDING_PITCH_PIXELS) * scale;
  }
  if (!number.empty())
  {
    width += 4.0f * scale + _painter.TextWidth(number, LINE_CELL_PIXELS);
  }

  const float left = std::floor(_layout.centerX - width * 0.5f);
  const float top = std::round(ORDER_TOP_PIXELS * scale);
  const float textTop = top + 9.0f * scale;
  const float middle = top + 20.0f * scale;
  _painter.Plate(HudRect{left - 12.0f * scale, top, left + width + 12.0f * scale, top + ORDER_HEIGHT_PIXELS * scale}, CUT_PIXELS * scale,
                 HudCut::BottomCorners, {});
  _painter.Icon(isOut && !IsCarryingCase(_board) ? HudIcon::OrderClear : HudIcon::Hub, {left + 11.0f * scale, middle}, 24.0f * scale,
                HUD_LIME_COLOR);
  _painter.Text(title, left + 34.0f * scale, textTop, LINE_CELL_PIXELS, HUD_PALE_COLOR);
  float x = left + 34.0f * scale + titleWidth + 23.0f * scale;
  for (std::uint32_t mark = 0; mark < marks; ++mark)
  {
    _painter.Diamond({x, middle}, STANDING_REACH_PIXELS * scale, HUD_RED_COLOR);
    x += STANDING_PITCH_PIXELS * scale;
  }
  if (!number.empty())
  {
    _painter.Text(number, x - 5.0f * scale, textTop, LINE_CELL_PIXELS, HUD_PALE_COLOR);
  }
}

void OrderGuide::AddMark(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena,
                         const ViewDesc& _view, std::uint32_t _widthPixels, std::uint32_t _heightPixels) const
{
  const std::optional<XMFLOAT3> destination = DestinationOf(_arena, _board);
  if (!destination.has_value())
  {
    return;
  }
  const bool isHub = _board.stage == OrderStage::Homeward || IsCarryingCase(_board);
  const float scale = _layout.scale;
  // A feed, a gate and a case are one thing each, and not everything that stands around them.
  constexpr float ONE_PIECE_METERS = 5.0f;
  const float aroundMeters = isHub ? HUB_RADIUS_METERS : SITE_PAD_RADIUS_METERS;
  const bool isOnePiece = _board.active.kind != OrderKind::Clear && !IsCarryingCase(_board);
  const XMFLOAT3 place = MarkPlaceOver(_arena, destination->x, destination->z, isOnePiece ? ONE_PIECE_METERS : aroundMeters);
  const ScreenMark mark =
    PlaceScreenMark(XMLoadFloat4x4(&_view.viewProjection), XMLoadFloat3(&place), _widthPixels, _heightPixels, MARK_MARGIN_PIXELS * scale);
  // Which way to turn for a place out of view is what the minimap says.
  if (!mark.isInView)
  {
    return;
  }
  // Raised by as much as hangs under it, so that the distance is not over what stands there.
  const float raised = std::max(mark.yPixels - MARK_RAISED_PIXELS * scale, MARK_MARGIN_PIXELS * scale);
  const HudPoint middle{std::floor(mark.xPixels), std::floor(raised)};
  _painter.Diamond(middle, MARK_REACH_PIXELS * scale, WithAlpha(HUD_INK_COLOR, 0.6f));
  _painter.Icon(isHub ? HudIcon::Hub : HudIcon::OrderClear, middle, (isHub ? 26.0f : 32.0f) * scale, HUD_LIME_COLOR);
  const float meters = std::hypot(destination->x - _view.ownFeet.x, destination->z - _view.ownFeet.z);
  const std::string distance = std::to_string(std::lround(meters)) + " M";
  const float half = _painter.TextWidth(distance, SMALL_CELL_PIXELS) * 0.5f + 8.0f * scale;
  _painter.Plate(HudRect{middle.x - half, middle.y + 24.0f * scale, middle.x + half, middle.y + 46.0f * scale}, 6.0f * scale,
                 HudCut::BottomCorners, {.edgePixels = 0.0f});
  _painter.CenteredText(distance, middle.x, middle.y + 29.0f * scale, SMALL_CELL_PIXELS, HUD_PALE_COLOR);
}

void OrderGuide::AddGate(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena,
                         const ViewDesc& _view) const
{
  if (!HasGate(_arena))
  {
    return;
  }
  const float scale = _layout.scale;
  const bool isOpen = _board.gateTrips > 0;
  const std::string trips = "GATE " + std::to_string(_board.gateTrips);
  const float left = std::round(_layout.left + MONEY_LEFT_PIXELS * scale);
  const float top = std::round(GATE_TOP_PIXELS * scale);
  _painter.Plate(HudRect{left, top, left + 24.0f * scale + _painter.TextWidth(trips, SMALL_CELL_PIXELS), top + GATE_HEIGHT_PIXELS * scale},
                 6.0f * scale, HudCut::BottomLeftAndTopRight, {});
  _painter.Text(trips, left + 12.0f * scale, top + 8.0f * scale, SMALL_CELL_PIXELS, isOpen ? HUD_LIME_COLOR : HUD_PALE_COLOR);

  // In the place of the prompts, because no other can be there: at the hub's gate, or at a feed that is being cut.
  std::string line;
  std::string under;
  const Arena::GateDesc& gate = *_arena.Hub().gate;
  const bool isCutting = _board.stage == OrderStage::Out && _board.active.kind != OrderKind::Clear && _board.workQuarters > 0;
  if (isCutting)
  {
    line = _board.active.kind == OrderKind::Shutdown ? "CUTTING THE FEED LINE" : "STARTING THE GENERATOR";
  }
  else if (!_view.showsPrompt && _board.stage == OrderStage::None &&
           std::hypot(_view.ownFeet.x - gate.xMeters, _view.ownFeet.z - gate.zMeters) <= GATE_PROMPT_METERS)
  {
    // The gate leads to the islands in turn, and a station's is dead behind whoever comes through it.
    const bool isStation = _board.gateSite < _arena.Sites().size() && _arena.Sites()[_board.gateSite].kit == SiteKitKind::Station;
    line = isOpen ? (isStation ? "WALK THROUGH: START THE GENERATORS" : "WALK THROUGH: STOP THE PRINTER") : "THE GATE IS SHUT";
    under = !isOpen     ? "BRING HOME A FAR ORDER TO OPEN IT"
            : isStation ? "THE GATE GOES DEAD BEHIND YOU. THIS SPENDS ONE TRIP"
                        : "THIS SPENDS ONE TRIP";
  }
  if (line.empty())
  {
    return;
  }
  const float width =
    std::max({_painter.TextWidth(line, LINE_CELL_PIXELS), _painter.TextWidth(under, SMALL_CELL_PIXELS), CUT_BAR_PIXELS * scale});
  const float promptLeft = std::floor(_layout.centerX - width * 0.5f);
  const float promptTop = std::round(_layout.centerY + PROMPT_BELOW_CENTER_PIXELS * scale);
  _painter.Plate(
    HudRect{promptLeft - 14.0f * scale, promptTop, promptLeft + width + 14.0f * scale, promptTop + (PROMPT_HEIGHT_PIXELS + 26.0f) * scale},
    CUT_PIXELS * scale, HudCut::TopLeftAndBottomRight, {});
  _painter.CenteredText(line, _layout.centerX, promptTop + 13.0f * scale, LINE_CELL_PIXELS, HUD_PALE_COLOR);
  if (isCutting)
  {
    const float share = static_cast<float>(_board.workQuarters) / static_cast<float>(WORK_QUARTERS);
    const float barTop = promptTop + 48.0f * scale;
    _painter.Rect({promptLeft, barTop, promptLeft + width, barTop + 8.0f * scale}, WithAlpha(HUD_PALE_COLOR, 0.25f));
    _painter.Rect({promptLeft, barTop, promptLeft + width * share, barTop + 8.0f * scale}, HUD_LIME_COLOR);
  }
  else
  {
    _painter.CenteredText(under, _layout.centerX, promptTop + 46.0f * scale, SMALL_CELL_PIXELS, HUD_LIME_COLOR);
  }
}

void OrderGuide::AddRisk(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena,
                         const ViewDesc& _view, std::uint32_t _widthPixels, std::uint32_t _heightPixels) const
{
  if (_board.stage != OrderStage::Out || _board.feedsAtRisk == 0 || _board.active.site >= _arena.Sites().size())
  {
    return;
  }
  const float scale = _layout.scale;
  const std::vector<Arena::FeedDesc>& feeds = _arena.Sites()[_board.active.site].feeds;
  for (std::size_t index = 0; index < feeds.size(); ++index)
  {
    if ((_board.feedsAtRisk >> index & 1U) == 0)
    {
      continue;
    }
    constexpr float ONE_PIECE_METERS = 5.0f;
    const XMFLOAT3 place = MarkPlaceOver(_arena, feeds[index].xMeters, feeds[index].zMeters, ONE_PIECE_METERS);
    const ScreenMark mark =
      PlaceScreenMark(XMLoadFloat4x4(&_view.viewProjection), XMLoadFloat3(&place), _widthPixels, _heightPixels, MARK_MARGIN_PIXELS * scale);
    if (mark.isInView)
    {
      const HudPoint middle{std::floor(mark.xPixels), std::floor(std::max(mark.yPixels, MARK_MARGIN_PIXELS * scale))};
      _painter.Diamond(middle, MARK_REACH_PIXELS * scale, WithAlpha(HUD_INK_COLOR, 0.6f));
      _painter.Diamond(middle, 0.6f * MARK_REACH_PIXELS * scale, HUD_RED_COLOR);
    }
  }
  // Under the line of the order, where it is read without looking away from the fight.
  const std::string_view warning = "A GENERATOR IS BEING SHUT OFF";
  const float half = _painter.TextWidth(warning, SMALL_CELL_PIXELS) * 0.5f + 12.0f * scale;
  const float top = std::round((ORDER_TOP_PIXELS + ORDER_HEIGHT_PIXELS + 6.0f) * scale);
  _painter.Plate(HudRect{_layout.centerX - half, top, _layout.centerX + half, top + 30.0f * scale}, 6.0f * scale, HudCut::BottomCorners,
                 {});
  _painter.CenteredText(warning, _layout.centerX, top + 8.0f * scale, SMALL_CELL_PIXELS, HUD_RED_COLOR);
}

void OrderGuide::AddBanner(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board) const
{
  if (Saying() == OrderEnding::None)
  {
    return;
  }
  const float scale = _layout.scale;
  const bool isPaid = Saying() == OrderEnding::Completed;
  const std::string_view title = isPaid ? "ORDER COMPLETE" : "ORDER FAILED";
  const float width = _painter.TextWidth(title, LARGE_CELL_PIXELS) + 154.0f * scale;
  const float left = std::floor(_layout.centerX - width * 0.5f);
  const float top = std::round(BANNER_TOP_PIXELS * scale);
  const float bottom = top + (isPaid ? PAID_BANNER_HEIGHT_PIXELS : BANNER_HEIGHT_PIXELS) * scale;
  const float slant = BANNER_SLANT_PIXELS * scale;
  const std::array<HudPoint, 4> corners{{{left + slant, top}, {left + width - slant, top}, {left + width, bottom}, {left, bottom}}};
  // A failed order is not the enemy's doing to the eye: its edge is pale and not red.
  _painter.Plate(corners, {.opacity = 0.88f, .edgeColor = isPaid ? HUD_LIME_COLOR : HUD_PALE_COLOR, .edgePixels = 4.0f});
  _painter.Icon(HudIcon::OrderClear, {left + 58.0f * scale, top + (isPaid ? 38.0f : 35.0f) * scale}, 42.0f * scale,
                isPaid ? HUD_LIME_COLOR : HUD_PALE_COLOR);
  _painter.Text(title, left + 94.0f * scale, top + 18.0f * scale, LARGE_CELL_PIXELS, HUD_PALE_COLOR);
  if (isPaid)
  {
    const std::string pay = "+" + std::to_string(_board.lastPay);
    const float payWidth = _painter.TextWidth(pay, LINE_CELL_PIXELS);
    _painter.Icon(HudIcon::Credits, {_layout.centerX - payWidth * 0.5f - 6.0f * scale, top + 76.0f * scale}, 24.0f * scale, HUD_PALE_COLOR);
    _painter.Text(pay, _layout.centerX - payWidth * 0.5f + 16.0f * scale, top + 66.0f * scale, LINE_CELL_PIXELS, HUD_PALE_COLOR);
  }
}

void OrderGuide::Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, const OrderBoard& _board, const Arena& _arena,
                       const ViewDesc& _view, std::vector<Neuron::OverlayVertex>& _vertices) const
{
  // Ground without a hub has no orders, and nothing is said about them there.
  const HudLayout layout = LayOutHud(_widthPixels, _heightPixels);
  const float scale = layout.scale;
  HudPainter painter(_vertices, scale, m_hasIcons);

  // In the world, and so under the parts that have a place of their own.
  AddMark(painter, layout, _board, _arena, _view, _widthPixels, _heightPixels);
  AddMinimap(painter, layout, _arena, _board, _view.ownFeet, _view.yawRadians);
  AddOrder(painter, layout, _board, _arena, _view.standing);

  // The money, below the soldier. It is lime while an order is being paid.
  {
    const std::string money = std::to_string(ShownMoney(_board));
    const std::uint32_t color = Saying() == OrderEnding::Completed ? HUD_LIME_COLOR : HUD_PALE_COLOR;
    const float left = std::round(layout.left + MONEY_LEFT_PIXELS * scale);
    const float top = std::round(MONEY_TOP_PIXELS * scale);
    painter.Plate(HudRect{left, top, left + 56.0f * scale + painter.TextWidth(money, LINE_CELL_PIXELS), top + MONEY_HEIGHT_PIXELS * scale},
                  CUT_PIXELS * scale, HudCut::BottomLeftAndTopRight, {});
    painter.Icon(HudIcon::Credits, {left + 23.0f * scale, top + 20.0f * scale}, 26.0f * scale, color);
    painter.Text(money, left + 44.0f * scale, top + 10.0f * scale, LINE_CELL_PIXELS, color);
  }

  AddRisk(painter, layout, _board, _arena, _view, _widthPixels, _heightPixels);
  AddGate(painter, layout, _board, _arena, _view);
  AddBanner(painter, layout, _board);

  // The prompts share a place: at the terminal the one that opens it, in the field the one that presses on.
  if (!_view.showsPrompt && _board.hasFurther && _board.stage == OrderStage::Homeward)
  {
    // What pressing on is and what it stakes, in two lines: the order and its pay, and what is carried.
    const std::string order = "PRESS ON: " + TitleOf(_arena, _board.further) + "  +" + std::to_string(_board.further.reward);
    const std::string stake = "BOTH PAID AT THE HUB OR NEITHER  " + std::to_string(_board.active.reward) + " AT STAKE";
    const float width = std::max(44.0f * scale + painter.TextWidth(order, LINE_CELL_PIXELS), painter.TextWidth(stake, SMALL_CELL_PIXELS));
    const float left = std::floor(layout.centerX - width * 0.5f);
    const float top = std::round(layout.centerY + PROMPT_BELOW_CENTER_PIXELS * scale);
    painter.Plate(HudRect{left - 10.0f * scale, top, left + width + 14.0f * scale, top + (PROMPT_HEIGHT_PIXELS + 26.0f) * scale},
                  CUT_PIXELS * scale, HudCut::TopLeftAndBottomRight, {});
    painter.Rect({left, top + 9.0f * scale, left + 30.0f * scale, top + 37.0f * scale}, HUD_PALE_COLOR);
    painter.CenteredText("E", left + 15.0f * scale, top + 13.0f * scale, LINE_CELL_PIXELS, HUD_DEEP_COLOR);
    painter.Text(order, left + 44.0f * scale, top + 13.0f * scale, LINE_CELL_PIXELS, HUD_PALE_COLOR);
    painter.Text(stake, left, top + 46.0f * scale, SMALL_CELL_PIXELS, HUD_LIME_COLOR);
  }

  // In the field the same key lifts the case of a Recover order (ADR-097), and what lifting it does is said before it is done.
  if (!_view.showsPrompt && IsAtCase(_board, XMLoadFloat3(&_view.ownFeet)))
  {
    const std::string_view line = "LIFT THE CASE";
    const std::string_view under =
      _board.caseState == CaseState::AtSite ? "A PACK COMES FOR WHOEVER TAKES IT. NO SPRINTING WITH IT" : "NO SPRINTING WITH IT";
    const float width = std::max(44.0f * scale + painter.TextWidth(line, LINE_CELL_PIXELS), painter.TextWidth(under, SMALL_CELL_PIXELS));
    const float left = std::floor(layout.centerX - width * 0.5f);
    const float top = std::round(layout.centerY + PROMPT_BELOW_CENTER_PIXELS * scale);
    painter.Plate(HudRect{left - 10.0f * scale, top, left + width + 14.0f * scale, top + (PROMPT_HEIGHT_PIXELS + 26.0f) * scale},
                  CUT_PIXELS * scale, HudCut::TopLeftAndBottomRight, {});
    painter.Rect({left, top + 9.0f * scale, left + 30.0f * scale, top + 37.0f * scale}, HUD_PALE_COLOR);
    painter.CenteredText("E", left + 15.0f * scale, top + 13.0f * scale, LINE_CELL_PIXELS, HUD_DEEP_COLOR);
    painter.Text(line, left + 44.0f * scale, top + 13.0f * scale, LINE_CELL_PIXELS, HUD_PALE_COLOR);
    painter.Text(under, left, top + 46.0f * scale, SMALL_CELL_PIXELS, HUD_LIME_COLOR);
  }
  // While it is carried the key puts it down: said under the line of the order, out of the way of the fight.
  if (IsCarryingCase(_board))
  {
    const std::string_view hint = "E PUTS THE CASE DOWN. NO SPRINTING WITH IT";
    const float half = painter.TextWidth(hint, SMALL_CELL_PIXELS) * 0.5f + 12.0f * scale;
    const float top = std::round((ORDER_TOP_PIXELS + ORDER_HEIGHT_PIXELS + 6.0f) * scale);
    painter.Plate(HudRect{layout.centerX - half, top, layout.centerX + half, top + 30.0f * scale}, 6.0f * scale, HudCut::BottomCorners, {});
    painter.CenteredText(hint, layout.centerX, top + 8.0f * scale, SMALL_CELL_PIXELS, HUD_PALE_COLOR);
  }

  if (_view.showsPrompt)
  {
    const std::string_view prompt = _board.stage == OrderStage::None ? "ORDERS" : "TERMINAL";
    const float width = 44.0f * scale + painter.TextWidth(prompt, LINE_CELL_PIXELS);
    const float left = std::floor(layout.centerX - width * 0.5f);
    const float top = std::round(layout.centerY + PROMPT_BELOW_CENTER_PIXELS * scale);
    painter.Plate(HudRect{left - 10.0f * scale, top, left + width + 14.0f * scale, top + PROMPT_HEIGHT_PIXELS * scale}, CUT_PIXELS * scale,
                  HudCut::TopLeftAndBottomRight, {});
    // The key, as a pale cap with a dark letter.
    painter.Rect({left, top + 9.0f * scale, left + 30.0f * scale, top + 37.0f * scale}, HUD_PALE_COLOR);
    painter.CenteredText("E", left + 15.0f * scale, top + 13.0f * scale, LINE_CELL_PIXELS, HUD_DEEP_COLOR);
    painter.Text(prompt, left + 44.0f * scale, top + 13.0f * scale, LINE_CELL_PIXELS, HUD_PALE_COLOR);
  }
}

} // namespace Game
