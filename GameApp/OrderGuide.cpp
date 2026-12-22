#include "pch.h"

#include "OrderGuide.h"

#include "BlockText.h"
#include "SiteKit.h"

#include <algorithm>
#include <cmath>
#include <string_view>

using namespace DirectX;

namespace Game
{

namespace
{

// Sizes in pixels of a picture 1080 high, as the HUD's are.
constexpr float LINE_TOP_PIXELS = 84.0f;
constexpr float LINE_CELL_PIXELS = 3.0f;
constexpr float SMALL_CELL_PIXELS = 2.0f;
constexpr float LINE_GAP_PIXELS = 10.0f;
constexpr float PLATE_BORDER_PIXELS = 8.0f;
constexpr float PROMPT_BELOW_CENTER_PIXELS = 96.0f;
constexpr float MONEY_LEFT_PIXELS = 48.0f;
constexpr float MONEY_TOP_PIXELS = 48.0f;
constexpr float MODULE_GAP_PIXELS = 12.0f;
constexpr float MARK_REACH_PIXELS = 9.0f;   // from the middle of the mark to a corner
constexpr float MARK_MARGIN_PIXELS = 64.0f; // a mark for a place out of view stays this far inside the edge
constexpr float MARK_TEXT_GAP_PIXELS = 6.0f;
// The mark floats this far over the ground of the place, about the height of a head, so that it is not in the dirt.
constexpr float MARK_ABOVE_GROUND_METERS = 2.0f;

constexpr std::string_view KIT_NAMES[] = {"RELAY", "DEPOT", "OUTPOST"};

void AddPlate(std::vector<Neuron::OverlayVertex>& _vertices, const HudRect& _text, float _scale)
{
  const float border = PLATE_BORDER_PIXELS * _scale;
  AddOverlayRect(_vertices, {_text.left - border, _text.top - border, _text.right + border, _text.bottom + border}, ORDER_BACK_COLOR);
}

// A line of text on a dark plate, its middle at `_centerPixels`. Returns where the next line starts.
float AddLine(std::vector<Neuron::OverlayVertex>& _vertices, std::string_view _text, float _centerPixels, float _topPixels,
              float _cellPixels, float _scale, std::uint32_t _color)
{
  const float width = TextWidthPixels(_text, _cellPixels);
  const float left = std::floor(_centerPixels - width * 0.5f);
  const float bottom = _topPixels + TextHeightPixels(_cellPixels);
  AddPlate(_vertices, {left, _topPixels, left + width, bottom}, _scale);
  AddText(_vertices, _text, left, _topPixels, _cellPixels, _color);
  return bottom + LINE_GAP_PIXELS * _scale + PLATE_BORDER_PIXELS * _scale;
}

} // namespace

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
  if (!_arena.Hub().has_value())
  {
    return false;
  }
  return std::hypot(XMVectorGetX(_feet) - _arena.Hub()->terminalXMeters, XMVectorGetZ(_feet) - _arena.Hub()->terminalZMeters) <=
         TERMINAL_REACH_METERS;
}

std::optional<XMFLOAT3> DestinationOf(const Arena& _arena, const OrderBoard& _board) noexcept
{
  if (_board.stage == OrderStage::Out && _board.active.site < _arena.Sites().size())
  {
    const Arena::SiteDesc& site = _arena.Sites()[_board.active.site];
    return XMFLOAT3{site.xMeters, site.padMeters + MARK_ABOVE_GROUND_METERS, site.zMeters};
  }
  if (_board.stage == OrderStage::Homeward && _arena.Hub().has_value())
  {
    const Arena::HubDesc& hub = *_arena.Hub();
    return XMFLOAT3{hub.xMeters, _arena.Ground().HeightMeters(hub.xMeters, hub.zMeters) + MARK_ABOVE_GROUND_METERS, hub.zMeters};
  }
  return std::nullopt;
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

void OrderGuide::Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, const OrderBoard& _board, const Arena& _arena,
                       const ViewDesc& _view, std::vector<Neuron::OverlayVertex>& _vertices) const
{
  // Ground without a hub has no orders, and nothing is said about them there.
  if (!_arena.Hub().has_value())
  {
    return;
  }
  const HudLayout layout = LayOutHud(_widthPixels, _heightPixels);
  const float cell = TextCellPixels(LINE_CELL_PIXELS, layout.scale);
  const float smallCell = TextCellPixels(SMALL_CELL_PIXELS, layout.scale);
  float top = std::floor(LINE_TOP_PIXELS * layout.scale);

  // The money, at the top left where nothing of the fight is. It is lime while an order is being paid.
  {
    const std::string money = "CREDITS " + std::to_string(ShownMoney(_board));
    const float left = std::floor(MONEY_LEFT_PIXELS * layout.scale);
    const float moneyTop = std::floor(MONEY_TOP_PIXELS * layout.scale);
    AddPlate(_vertices, {left, moneyTop, left + TextWidthPixels(money, cell), moneyTop + TextHeightPixels(cell)}, layout.scale);
    AddText(_vertices, money, left, moneyTop, cell, Saying() == OrderEnding::Completed ? ORDER_COLOR : ORDER_TEXT_COLOR);

    // Below it, the modules the player owns, each with its key: lime when it would fire, dim when
    // it would not, and the overcharge with the seconds until it is ready.
    float moduleTop = moneyTop + TextHeightPixels(cell) + std::floor(MODULE_GAP_PIXELS * layout.scale);
    const auto addModule = [&](const std::string& _line, bool _isReady)
    {
      AddPlate(_vertices, {left, moduleTop, left + TextWidthPixels(_line, smallCell), moduleTop + TextHeightPixels(smallCell)},
               layout.scale);
      AddText(_vertices, _line, left, moduleTop, smallCell, _isReady ? ORDER_COLOR : ORDER_DIM_COLOR);
      moduleTop += TextHeightPixels(smallCell) + std::floor(MODULE_GAP_PIXELS * layout.scale);
    };
    if (Owns(_board.modules, ModuleKind::Overcharge))
    {
      const std::uint32_t seconds = (_view.overchargeTicksLeft + TICKS_PER_SECOND - 1U) / TICKS_PER_SECOND;
      addModule(seconds > 0 ? "R OVERCHARGE " + std::to_string(seconds) : std::string("R OVERCHARGE"), seconds == 0);
    }
    if (Owns(_board.modules, ModuleKind::JumpJet))
    {
      addModule("F JUMP JET", _view.energyPoints >= JUMP_JET_ENERGY_POINTS);
    }
  }

  // How the last order ended goes first, for as long as it is said.
  if (Saying() == OrderEnding::Completed)
  {
    top = AddLine(_vertices, "ORDER COMPLETE", layout.centerX, top, cell, layout.scale, ORDER_COLOR);
    top = AddLine(_vertices, "PAID " + std::to_string(_board.lastPay), layout.centerX, top, cell, layout.scale, ORDER_TEXT_COLOR);
  }
  else if (Saying() == OrderEnding::Failed)
  {
    top = AddLine(_vertices, "ORDER FAILED", layout.centerX, top, cell, layout.scale, ORDER_FAILED_COLOR);
  }

  if (_board.stage == OrderStage::Out)
  {
    top = AddLine(_vertices, TitleOf(_arena, _board.active), layout.centerX, top, cell, layout.scale, ORDER_COLOR);
    (void)AddLine(_vertices, std::to_string(_view.standing) + " STANDING", layout.centerX, top, smallCell, layout.scale, ORDER_TEXT_COLOR);
  }
  else if (_board.stage == OrderStage::Homeward)
  {
    top = AddLine(_vertices, SiteNameOf(_arena, _board.active.site) + " CLEARED", layout.centerX, top, cell, layout.scale, ORDER_COLOR);
    (void)AddLine(_vertices, "RETURN TO THE HUB", layout.centerX, top, smallCell, layout.scale, ORDER_TEXT_COLOR);
  }
  else if (Saying() == OrderEnding::None)
  {
    (void)AddLine(_vertices, "NO ORDER", layout.centerX, top, smallCell, layout.scale, ORDER_DIM_COLOR);
  }

  // The mark over where to go, and under it how far that is.
  if (const std::optional<XMFLOAT3> destination = DestinationOf(_arena, _board))
  {
    const XMVECTOR place = XMLoadFloat3(&*destination);
    const ScreenMark mark =
      PlaceScreenMark(XMLoadFloat4x4(&_view.viewProjection), place, _widthPixels, _heightPixels, MARK_MARGIN_PIXELS * layout.scale);
    const float x = std::floor(mark.xPixels);
    const float y = std::floor(mark.yPixels);
    const float reach = MARK_REACH_PIXELS * layout.scale;
    const float outline = reach + 2.0f * layout.scale;
    // A square on its corner: dark and larger, then lime. Out of view it is hollow, so that it reads as "that way".
    const auto addDiamond = [&_vertices, x, y](float _reach, std::uint32_t _color)
    {
      _vertices.push_back({x, y - _reach, _color});
      _vertices.push_back({x + _reach, y, _color});
      _vertices.push_back({x, y + _reach, _color});
      _vertices.push_back({x, y - _reach, _color});
      _vertices.push_back({x, y + _reach, _color});
      _vertices.push_back({x - _reach, y, _color});
    };
    addDiamond(outline, ORDER_BACK_COLOR);
    addDiamond(reach, ORDER_COLOR);
    if (!mark.isInView)
    {
      addDiamond(reach * 0.5f, ORDER_BACK_COLOR);
    }
    const float meters = std::hypot(destination->x - _view.ownFeet.x, destination->z - _view.ownFeet.z);
    const std::string distance = std::to_string(std::lround(meters)) + " M";
    const float width = TextWidthPixels(distance, smallCell);
    const float left = std::floor(x - width * 0.5f);
    const float textTop = y + outline + MARK_TEXT_GAP_PIXELS * layout.scale;
    AddOverlayRect(_vertices,
                   {left - 3.0f * layout.scale, textTop - 3.0f * layout.scale, left + width + 3.0f * layout.scale,
                    textTop + TextHeightPixels(smallCell) + 3.0f * layout.scale},
                   ORDER_BACK_COLOR);
    AddText(_vertices, distance, left, textTop, smallCell, ORDER_TEXT_COLOR);
  }

  if (_view.showsPrompt)
  {
    const std::string_view prompt = _board.stage == OrderStage::None ? "E - ORDERS" : "E - TERMINAL";
    (void)AddLine(_vertices, prompt, layout.centerX, std::floor(layout.centerY + PROMPT_BELOW_CENTER_PIXELS * layout.scale), cell,
                  layout.scale, ORDER_COLOR);
  }
}

} // namespace Game
