#include "pch.h"

#include "PanelPointer.h"

#include "Motion.h"

#include <algorithm>

namespace Game
{

namespace
{

constexpr float POINTER_PIXELS = 22.0f; // of a picture 1080 high
constexpr std::uint32_t POINTER_COLOR = Neuron::PackColor(255, 255, 255, 255);
constexpr std::uint32_t POINTER_OUTLINE_COLOR = Neuron::PackColor(0, 0, 0, 220);

// An arrowhead with its tip at the point, pointing up and to the left.
void AddArrow(std::vector<Neuron::OverlayVertex>& _vertices, float _x, float _y, float _size, std::uint32_t _color)
{
  _vertices.push_back({_x, _y, _color});
  _vertices.push_back({_x + _size * 0.72f, _y + _size * 0.72f, _color});
  _vertices.push_back({_x, _y + _size, _color});
}

} // namespace

void PanelPointer::Open(float _x, float _y) noexcept
{
  m_isOpen = true;
  m_x = _x;
  m_y = _y;
  // Whichever of these are down when the panel closes were pressed for it, or under it.
  m_heldButtons = Button::FIRE | Button::JUMP | Button::DASH | Button::JET | Button::OVERCHARGE;
}

std::uint8_t PanelPointer::ButtonsFor(std::uint8_t _down) noexcept
{
  if (m_isOpen)
  {
    return 0;
  }
  m_heldButtons = static_cast<std::uint8_t>(m_heldButtons & _down);
  return static_cast<std::uint8_t>(_down & ~m_heldButtons);
}

void PanelPointer::Move(float _xCounts, float _yCounts, std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept
{
  // A count of the mouse is a pixel, as it is for the pointer of the desktop without its speeding up.
  m_x = std::clamp(m_x + _xCounts, 0.0f, std::max(static_cast<float>(_widthPixels) - 1.0f, 0.0f));
  m_y = std::clamp(m_y + _yCounts, 0.0f, std::max(static_cast<float>(_heightPixels) - 1.0f, 0.0f));
}

bool PanelPointer::IsOn(const HudRect& _rect) const noexcept
{
  return m_x >= _rect.left && m_x < _rect.right && m_y >= _rect.top && m_y < _rect.bottom;
}

void PanelPointer::Build(float _scale, std::vector<Neuron::OverlayVertex>& _vertices) const
{
  // Dark and a little larger, then white.
  const float size = POINTER_PIXELS * _scale;
  AddArrow(_vertices, m_x - 2.0f * _scale, m_y - 3.0f * _scale, size + 6.0f * _scale, POINTER_OUTLINE_COLOR);
  AddArrow(_vertices, m_x, m_y, size, POINTER_COLOR);
}

} // namespace Game
