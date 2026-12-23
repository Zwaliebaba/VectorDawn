#include "pch.h"

#include "OrderGuide.h"

#include "Minimap.h"
#include "SiteKit.h"

#include <algorithm>
#include <array>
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

constexpr std::string_view KIT_NAMES[] = {"RELAY", "DEPOT", "OUTPOST"};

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
  // There is one kind of order, and this is its word.
  return "CLEAR " + SiteNameOf(_arena, _offer.site);
}

bool XM_CALLCONV IsAtTerminal(const Arena& _arena, FXMVECTOR _feet) noexcept
{
  return std::hypot(XMVectorGetX(_feet) - _arena.Hub().terminalXMeters, XMVectorGetZ(_feet) - _arena.Hub().terminalZMeters) <=
         TERMINAL_REACH_METERS;
}

std::optional<XMFLOAT3> DestinationOf(const Arena& _arena, const OrderBoard& _board) noexcept
{
  if (_board.stage == OrderStage::Out && _board.active.site < _arena.Sites().size())
  {
    const Arena::SiteDesc& site = _arena.Sites()[_board.active.site];
    return XMFLOAT3{site.xMeters, site.padMeters + DESTINATION_ABOVE_GROUND_METERS, site.zMeters};
  }
  if (_board.stage == OrderStage::Homeward)
  {
    const Arena::HubDesc& hub = _arena.Hub();
    return XMFLOAT3{hub.xMeters, _arena.Ground().HeightMeters(hub.xMeters, hub.zMeters) + DESTINATION_ABOVE_GROUND_METERS, hub.zMeters};
  }
  return std::nullopt;
}

XMFLOAT3 MarkPlaceOver(const Arena& _arena, float _xMeters, float _zMeters, float _radiusMeters) noexcept
{
  XMFLOAT3 place{_xMeters, _arena.Ground().HeightMeters(_xMeters, _zMeters), _zMeters};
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
  const std::string title = (isOut ? TitleOf(_arena, _board.active) : std::string("RETURN TO THE HUB")) + carried;
  // A mark for each of the garrison that still stands, and no word for it: they are the red ones.
  const std::uint32_t standing = isOut ? _standing : 0;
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
  _painter.Icon(isOut ? HudIcon::OrderClear : HudIcon::Hub, {left + 11.0f * scale, middle}, 24.0f * scale, HUD_LIME_COLOR);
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
  const bool isHub = _board.stage == OrderStage::Homeward;
  const float scale = _layout.scale;
  const XMFLOAT3 place = MarkPlaceOver(_arena, destination->x, destination->z, isHub ? HUB_RADIUS_METERS : SITE_PAD_RADIUS_METERS);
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
