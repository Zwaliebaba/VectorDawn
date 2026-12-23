#include "pch.h"

#include "OrderPanel.h"

#include "BlockText.h"
#include "OrderGuide.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace Game
{

namespace
{

// Sizes in pixels of a picture 1080 high.
constexpr float DESIGN_HEIGHT_PIXELS = 1080.0f;
constexpr float SMALLEST_SCALE = 0.5f;
constexpr float PANEL_WIDTH_PIXELS = 780.0f;
constexpr float PANEL_HEIGHT_PIXELS = 660.0f;
constexpr float WIDEST_PANEL_SHARE = 0.94f; // of the picture
constexpr float PADDING_PIXELS = 28.0f;
constexpr float HEADER_PIXELS = 84.0f; // from the top of the panel to the first row
constexpr float ROW_HEIGHT_PIXELS = 110.0f;
constexpr float ROW_GAP_PIXELS = 14.0f;
constexpr float MODULES_GAP_PIXELS = 20.0f; // from the last row to the modules
constexpr float MODULE_HEIGHT_PIXELS = 96.0f;
constexpr float BORDER_PIXELS = 2.0f;
constexpr float TITLE_CELL_PIXELS = 4.0f;
constexpr float NAME_CELL_PIXELS = 3.0f;
constexpr float SMALL_CELL_PIXELS = 2.0f;
constexpr float PIP_PIXELS = 14.0f;
constexpr float PIP_GAP_PIXELS = 6.0f;
constexpr float POINTER_PIXELS = 22.0f;

constexpr std::uint32_t PANEL_COLOR = Neuron::PackColor(8, 12, 9, 228);
constexpr std::uint32_t ROW_COLOR = Neuron::PackColor(26, 36, 26, 235);
constexpr std::uint32_t ROW_POINTED_COLOR = Neuron::PackColor(52, 84, 30, 245);
constexpr std::uint32_t POINTER_COLOR = Neuron::PackColor(255, 255, 255, 255);
constexpr std::uint32_t POINTER_OUTLINE_COLOR = Neuron::PackColor(0, 0, 0, 220);

[[nodiscard]] bool Holds(const HudRect& _rect, float _x, float _y) noexcept
{
  return _x >= _rect.left && _x < _rect.right && _y >= _rect.top && _y < _rect.bottom;
}

// What a module is called on the panel, and what it does in a few words.
[[nodiscard]] constexpr std::string_view NameOf(ModuleKind _kind) noexcept
{
  return _kind == ModuleKind::Overcharge ? "OVERCHARGE" : "JUMP JET";
}
[[nodiscard]] constexpr std::string_view UseOf(ModuleKind _kind) noexcept
{
  return _kind == ModuleKind::Overcharge ? "R: HALF THE SHIELD BACK" : "F: FIVE METERS UP";
}

// The edge of a rectangle, drawn inside it.
void AddFrame(std::vector<Neuron::OverlayVertex>& _vertices, const HudRect& _rect, float _thickness, std::uint32_t _color)
{
  AddOverlayRect(_vertices, {_rect.left, _rect.top, _rect.right, _rect.top + _thickness}, _color);
  AddOverlayRect(_vertices, {_rect.left, _rect.bottom - _thickness, _rect.right, _rect.bottom}, _color);
  AddOverlayRect(_vertices, {_rect.left, _rect.top + _thickness, _rect.left + _thickness, _rect.bottom - _thickness}, _color);
  AddOverlayRect(_vertices, {_rect.right - _thickness, _rect.top + _thickness, _rect.right, _rect.bottom - _thickness}, _color);
}

// The pointer: an arrowhead with its tip at the point, pointing up and to the left.
void AddPointer(std::vector<Neuron::OverlayVertex>& _vertices, float _x, float _y, float _size, std::uint32_t _color)
{
  _vertices.push_back({_x, _y, _color});
  _vertices.push_back({_x + _size * 0.72f, _y + _size * 0.72f, _color});
  _vertices.push_back({_x, _y + _size, _color});
}

} // namespace

OrderPanelLayout LayOutOrderPanel(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  const float width = static_cast<float>(_widthPixels);
  const float height = static_cast<float>(_heightPixels);
  OrderPanelLayout layout;
  // The panel is made smaller for a picture it would not fit, and everything in it with it.
  layout.scale = std::max(height / DESIGN_HEIGHT_PIXELS, SMALLEST_SCALE);
  layout.scale =
    std::min({layout.scale, width * WIDEST_PANEL_SHARE / PANEL_WIDTH_PIXELS, height * WIDEST_PANEL_SHARE / PANEL_HEIGHT_PIXELS});
  const float panelWidth = std::floor(PANEL_WIDTH_PIXELS * layout.scale);
  const float panelHeight = std::floor(PANEL_HEIGHT_PIXELS * layout.scale);
  const float left = std::floor((width - panelWidth) * 0.5f);
  const float top = std::floor((height - panelHeight) * 0.5f);
  layout.panel = {left, top, left + panelWidth, top + panelHeight};

  const float padding = std::floor(PADDING_PIXELS * layout.scale);
  float rowTop = top + std::floor(HEADER_PIXELS * layout.scale);
  for (HudRect& row : layout.rows)
  {
    row = {left + padding, rowTop, left + panelWidth - padding, rowTop + std::floor(ROW_HEIGHT_PIXELS * layout.scale)};
    rowTop = row.bottom + std::floor(ROW_GAP_PIXELS * layout.scale);
  }

  // The modules: side by side over the width of the rows.
  const float modulesTop = layout.rows.back().bottom + std::floor(MODULES_GAP_PIXELS * layout.scale);
  const float gap = std::floor(ROW_GAP_PIXELS * layout.scale);
  const float count = static_cast<float>(layout.modules.size());
  const float moduleWidth = std::floor((panelWidth - 2.0f * padding - gap * (count - 1.0f)) / count);
  float moduleLeft = left + padding;
  for (HudRect& module : layout.modules)
  {
    module = {moduleLeft, modulesTop, moduleLeft + moduleWidth, modulesTop + std::floor(MODULE_HEIGHT_PIXELS * layout.scale)};
    moduleLeft = module.right + gap;
  }
  return layout;
}

void OrderPanel::Open(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  m_isOpen = true;
  m_pointerX = static_cast<float>(_widthPixels) * 0.5f;
  m_pointerY = static_cast<float>(_heightPixels) * 0.5f;
}

void OrderPanel::MovePointer(float _xCounts, float _yCounts, std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  // A count of the mouse is a pixel, as it is for the pointer of the desktop without its speeding up.
  m_pointerX = std::clamp(m_pointerX + _xCounts, 0.0f, std::max(static_cast<float>(_widthPixels) - 1.0f, 0.0f));
  m_pointerY = std::clamp(m_pointerY + _yCounts, 0.0f, std::max(static_cast<float>(_heightPixels) - 1.0f, 0.0f));
}

std::uint8_t OrderPanel::ButtonsFor(std::uint8_t _down) noexcept
{
  constexpr std::uint8_t ACT_ON_PRESS = Button::FIRE | Button::JUMP | Button::DASH | Button::JET | Button::OVERCHARGE;
  if (m_isOpen)
  {
    // Whichever of them are down when it closes were pressed for the panel, or under it.
    m_heldButtons = ACT_ON_PRESS;
    return 0;
  }
  m_heldButtons = static_cast<std::uint8_t>(m_heldButtons & _down);
  return static_cast<std::uint8_t>(_down & ~m_heldButtons);
}

std::optional<std::size_t> OrderPanel::Pointed(std::uint32_t _widthPixels, std::uint32_t _heightPixels,
                                               const OrderBoard& _board) const noexcept
{
  if (!m_isOpen || _board.stage != OrderStage::None)
  {
    return std::nullopt;
  }
  const OrderPanelLayout layout = LayOutOrderPanel(_widthPixels, _heightPixels);
  const std::size_t offers = std::min<std::size_t>(_board.offerCount, BOARD_OFFERS);
  for (std::size_t index = 0; index < offers; ++index)
  {
    if (Holds(layout.rows[index], m_pointerX, m_pointerY))
    {
      return index;
    }
  }
  return std::nullopt;
}

std::optional<ModuleKind> OrderPanel::PointedModule(std::uint32_t _widthPixels, std::uint32_t _heightPixels,
                                                    const OrderBoard& _board) const noexcept
{
  if (!m_isOpen)
  {
    return std::nullopt;
  }
  const OrderPanelLayout layout = LayOutOrderPanel(_widthPixels, _heightPixels);
  for (std::size_t index = 0; index < MODULES_FOR_SALE.size(); ++index)
  {
    const ModuleKind kind = MODULES_FOR_SALE[index];
    if (Holds(layout.modules[index], m_pointerX, m_pointerY) && !Owns(_board.modules, kind) && _board.money >= PriceOf(kind))
    {
      return kind;
    }
  }
  return std::nullopt;
}

void OrderPanel::Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, const OrderBoard& _board, const Arena& _arena,
                       std::vector<Neuron::OverlayVertex>& _vertices) const
{
  if (!m_isOpen)
  {
    return;
  }
  const OrderPanelLayout layout = LayOutOrderPanel(_widthPixels, _heightPixels);
  const float scale = layout.scale;
  const float padding = std::floor(PADDING_PIXELS * scale);
  const float border = std::max(std::round(BORDER_PIXELS * scale), 1.0f);
  const float titleCell = TextCellPixels(TITLE_CELL_PIXELS, scale);
  const float nameCell = TextCellPixels(NAME_CELL_PIXELS, scale);
  const float smallCell = TextCellPixels(SMALL_CELL_PIXELS, scale);
  const bool isBoardOpen = _board.stage == OrderStage::None;

  AddOverlayRect(_vertices, layout.panel, PANEL_COLOR);
  AddFrame(_vertices, layout.panel, border, ORDER_COLOR);
  AddText(_vertices, "ORDERS", layout.panel.left + padding, layout.panel.top + padding, titleCell, ORDER_COLOR);
  // At the right of the title: the money, and below it how the player has done so far.
  const std::string money = "CREDITS " + std::to_string(_board.money);
  AddText(_vertices, money, layout.panel.right - padding - TextWidthPixels(money, nameCell), layout.panel.top + padding, nameCell,
          ORDER_TEXT_COLOR);
  const std::string tally = "HOME " + std::to_string(_board.completed) + "  FAILED " + std::to_string(_board.failed);
  AddText(_vertices, tally, layout.panel.right - padding - TextWidthPixels(tally, smallCell),
          layout.panel.top + padding + TextHeightPixels(nameCell) + std::floor(6.0f * scale), smallCell, ORDER_DIM_COLOR);

  const std::optional<std::size_t> pointed = Pointed(_widthPixels, _heightPixels, _board);
  const std::size_t offers = std::min<std::size_t>(_board.offerCount, BOARD_OFFERS);
  for (std::size_t index = 0; index < offers; ++index)
  {
    const HudRect& row = layout.rows[index];
    const OrderOffer& offer = _board.offers[index];
    const bool isPointed = pointed == index;
    AddOverlayRect(_vertices, row, isPointed ? ROW_POINTED_COLOR : ROW_COLOR);
    if (isPointed)
    {
      AddFrame(_vertices, row, border, ORDER_COLOR);
    }
    // While an order is out the offers can be read and not taken, and they are dim to say so.
    const std::uint32_t nameColor = isBoardOpen ? ORDER_TEXT_COLOR : ORDER_DIM_COLOR;
    const float inner = std::floor(18.0f * scale);
    const float nameTop = row.top + inner;
    AddText(_vertices, TitleOf(_arena, offer), row.left + inner, nameTop, nameCell, nameColor);

    // How far the site is from the hub, at the right of the name.
    if (offer.site < _arena.Sites().size() && _arena.Hub().has_value())
    {
      const Arena::SiteDesc& site = _arena.Sites()[offer.site];
      const float meters = std::hypot(site.xMeters - _arena.Hub()->xMeters, site.zMeters - _arena.Hub()->zMeters);
      const std::string distance = std::to_string(std::lround(meters)) + " M";
      AddText(_vertices, distance, row.right - inner - TextWidthPixels(distance, nameCell), nameTop, nameCell, nameColor);
    }

    // Below the name: the strength as five pips, and what the order pays.
    const float lowerTop = row.bottom - inner - TextHeightPixels(smallCell);
    AddText(_vertices, "STRENGTH", row.left + inner, lowerTop, smallCell, ORDER_DIM_COLOR);
    const float pip = std::floor(PIP_PIXELS * scale);
    float pipLeft = row.left + inner + TextWidthPixels("STRENGTH", smallCell) + std::floor(14.0f * scale);
    for (std::uint8_t point = WEAKEST_ORDER_STRENGTH; point <= STRONGEST_ORDER_STRENGTH; ++point)
    {
      const HudRect square{pipLeft, lowerTop, pipLeft + pip, lowerTop + pip};
      if (point <= offer.strength)
      {
        AddOverlayRect(_vertices, square, isBoardOpen ? ORDER_COLOR : ORDER_DIM_COLOR);
      }
      else
      {
        AddFrame(_vertices, square, border, ORDER_DIM_COLOR);
      }
      pipLeft += pip + std::floor(PIP_GAP_PIXELS * scale);
    }
    const std::string pays = "PAYS " + std::to_string(offer.reward);
    AddText(_vertices, pays, row.right - inner - TextWidthPixels(pays, smallCell), lowerTop, smallCell, ORDER_DIM_COLOR);
  }

  // The modules. One that is owned is lime and says so, one that can be bought says its price, and
  // one that cannot says how much is missing.
  const std::optional<ModuleKind> pointedModule = PointedModule(_widthPixels, _heightPixels, _board);
  for (std::size_t index = 0; index < MODULES_FOR_SALE.size(); ++index)
  {
    const ModuleKind kind = MODULES_FOR_SALE[index];
    const HudRect& box = layout.modules[index];
    const bool isOwned = Owns(_board.modules, kind);
    const bool isPointed = pointedModule == kind;
    const std::uint32_t price = PriceOf(kind);
    AddOverlayRect(_vertices, box, isPointed ? ROW_POINTED_COLOR : ROW_COLOR);
    if (isPointed || isOwned)
    {
      AddFrame(_vertices, box, border, isOwned ? ORDER_DIM_COLOR : ORDER_COLOR);
    }
    const float inner = std::floor(14.0f * scale);
    const bool isInReach = isOwned || _board.money >= price;
    AddText(_vertices, NameOf(kind), box.left + inner, box.top + inner, nameCell, isInReach ? ORDER_TEXT_COLOR : ORDER_DIM_COLOR);
    const std::string state = isOwned                 ? std::string("OWNED")
                              : _board.money >= price ? "BUY " + std::to_string(price)
                                                      : "NEED " + std::to_string(price - _board.money) + " MORE";
    AddText(_vertices, state, box.right - inner - TextWidthPixels(state, smallCell),
            box.top + inner + (TextHeightPixels(nameCell) - TextHeightPixels(smallCell)), smallCell,
            isOwned || isInReach ? ORDER_COLOR : ORDER_DIM_COLOR);
    AddText(_vertices, UseOf(kind), box.left + inner, box.bottom - inner - TextHeightPixels(smallCell), smallCell, ORDER_DIM_COLOR);
  }

  // The last line says what a click does, or why it does nothing.
  const float footTop = layout.panel.bottom - padding - TextHeightPixels(smallCell);
  if (isBoardOpen)
  {
    AddText(_vertices, offers > 0 ? "CLICK AN ORDER TO TAKE IT, A MODULE TO BUY IT" : "NO ORDERS", layout.panel.left + padding, footTop,
            smallCell, ORDER_TEXT_COLOR);
  }
  else
  {
    const std::string out = "OUT: " + TitleOf(_arena, _board.active) + " - ONE ORDER AT A TIME";
    AddText(_vertices, out, layout.panel.left + padding, footTop, smallCell, ORDER_COLOR);
  }
  const std::string_view closes = "E CLOSES";
  AddText(_vertices, closes, layout.panel.right - padding - TextWidthPixels(closes, smallCell), footTop, smallCell, ORDER_DIM_COLOR);

  // The pointer goes over everything: dark and a little larger, then white.
  const float size = POINTER_PIXELS * scale;
  AddPointer(_vertices, m_pointerX - 2.0f * scale, m_pointerY - 3.0f * scale, size + 6.0f * scale, POINTER_OUTLINE_COLOR);
  AddPointer(_vertices, m_pointerX, m_pointerY, size, POINTER_COLOR);
}

} // namespace Game
