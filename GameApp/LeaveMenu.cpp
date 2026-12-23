#include "pch.h"

#include "LeaveMenu.h"

#include "BlockText.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace Game
{

namespace
{

// Sizes in pixels of a picture 1080 high.
constexpr float DESIGN_HEIGHT_PIXELS = 1080.0f;
constexpr float SMALLEST_SCALE = 0.5f; // as the HUD's
constexpr float PLATE_WIDTH_PIXELS = 360.0f;
constexpr float PADDING_PIXELS = 24.0f;
constexpr float CHOICE_HEIGHT_PIXELS = 64.0f;
constexpr float CHOICE_GAP_PIXELS = 12.0f;
constexpr float FOOT_GAP_PIXELS = 18.0f; // from the last choice to the line below it
constexpr float FOOT_HEIGHT_PIXELS = 14.0f;
constexpr float CUT_PIXELS = 16.0f;
constexpr float CHOICE_CUT_PIXELS = 10.0f;
constexpr float CHOICE_CELL_PIXELS = 4.0f;
constexpr float SMALL_CELL_PIXELS = 2.0f;
constexpr float PLATE_OPACITY = 0.9f;

constexpr float DIM_SHARE = 0.7f; // of the line below the choices

// The choice under the pointer is pale with dark letters, as a key on the HUD is; the other is a plate.
void AddChoice(HudPainter& _painter, const HudRect& _rect, std::string_view _name, bool _isPointed)
{
  const float scale = _painter.Scale();
  _painter.Plate(_rect, std::floor(CHOICE_CUT_PIXELS * scale), HudCut::BottomLeftAndTopRight, {.opacity = 1.0f});
  if (_isPointed)
  {
    const float inset = std::max(std::round(4.0f * scale), 1.0f);
    _painter.Rect({_rect.left + inset, _rect.top + inset, _rect.right - inset, _rect.bottom - inset}, HUD_PALE_COLOR);
  }
  const float top = std::floor((_rect.top + _rect.bottom - TextHeightPixels(TextCellPixels(CHOICE_CELL_PIXELS, scale))) * 0.5f);
  _painter.CenteredText(_name, (_rect.left + _rect.right) * 0.5f, top, CHOICE_CELL_PIXELS, _isPointed ? HUD_INK_COLOR : HUD_PALE_COLOR);
}

} // namespace

LeaveMenuLayout LayOutLeaveMenu(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  const float width = static_cast<float>(_widthPixels);
  const float height = static_cast<float>(_heightPixels);
  LeaveMenuLayout layout;
  layout.scale = std::max(height / DESIGN_HEIGHT_PIXELS, SMALLEST_SCALE);
  const float plateWidth = std::floor(PLATE_WIDTH_PIXELS * layout.scale);
  const float padding = std::floor(PADDING_PIXELS * layout.scale);
  const float choiceHeight = std::floor(CHOICE_HEIGHT_PIXELS * layout.scale);
  const float gap = std::floor(CHOICE_GAP_PIXELS * layout.scale);
  const float foot = std::floor((FOOT_GAP_PIXELS + FOOT_HEIGHT_PIXELS) * layout.scale);
  const float plateHeight = 2.0f * padding + 2.0f * choiceHeight + gap + foot;
  const float left = std::floor((width - plateWidth) * 0.5f);
  const float top = std::floor((height - plateHeight) * 0.5f);
  layout.plate = {left, top, left + plateWidth, top + plateHeight};
  layout.resume = {left + padding, top + padding, left + plateWidth - padding, top + padding + choiceHeight};
  layout.quit = {layout.resume.left, layout.resume.bottom + gap, layout.resume.right, layout.resume.bottom + gap + choiceHeight};
  return layout;
}

void LeaveMenu::Open(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  const HudRect resume = LayOutLeaveMenu(_widthPixels, _heightPixels).resume;
  // Low and to the right of the word, so that the pointer does not cover it.
  m_pointer.Open(std::floor(resume.left + (resume.right - resume.left) * 0.8f), std::floor((resume.top + resume.bottom) * 0.5f));
}

std::optional<LeaveChoice> LeaveMenu::Pointed(std::uint32_t _widthPixels, std::uint32_t _heightPixels) const noexcept
{
  if (!IsOpen())
  {
    return std::nullopt;
  }
  const LeaveMenuLayout layout = LayOutLeaveMenu(_widthPixels, _heightPixels);
  if (m_pointer.IsOn(layout.resume))
  {
    return LeaveChoice::Resume;
  }
  if (m_pointer.IsOn(layout.quit))
  {
    return LeaveChoice::Quit;
  }
  return std::nullopt;
}

void LeaveMenu::Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, std::vector<Neuron::OverlayVertex>& _vertices) const
{
  if (!IsOpen())
  {
    return;
  }
  const LeaveMenuLayout layout = LayOutLeaveMenu(_widthPixels, _heightPixels);
  HudPainter painter(_vertices, layout.scale, false);
  painter.Plate(layout.plate, std::floor(CUT_PIXELS * layout.scale), HudCut::BottomCorners, {.opacity = PLATE_OPACITY});
  const std::optional<LeaveChoice> pointed = Pointed(_widthPixels, _heightPixels);
  AddChoice(painter, layout.resume, "RESUME", pointed == LeaveChoice::Resume);
  AddChoice(painter, layout.quit, "QUIT", pointed == LeaveChoice::Quit);
  // Said, because in most games a menu stops the fight.
  painter.CenteredText("THE GAME DOES NOT PAUSE", (layout.plate.left + layout.plate.right) * 0.5f,
                       layout.quit.bottom + std::floor(FOOT_GAP_PIXELS * layout.scale), SMALL_CELL_PIXELS,
                       WithAlpha(HUD_PALE_COLOR, DIM_SHARE));
  m_pointer.Build(layout.scale, _vertices);
}

} // namespace Game
