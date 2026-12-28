#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game
{

/// Something that is kicked away from rest and comes straight back without swinging past: a critically
/// damped spring, stepped exactly, so that it does the same at every frame rate. Kicks that come before
/// it is back add up, to no more than it is made to go.
class KickSpring
{
public:
  /// One kick alone is at its furthest after `_peakSeconds`, and all but over after five times that.
  constexpr KickSpring(float _peakSeconds, float _furthest) noexcept
    : m_perSecond(1.0f / _peakSeconds),
      m_furthest(_furthest)
  {
  }

  /// Kick it so that from rest it would go `_peak` far, either way.
  constexpr void Kick(float _peak) noexcept
  {
    m_speed += _peak * std::numbers::e_v<float> * m_perSecond;
  }

  void Advance(float _deltaSeconds) noexcept
  {
    if (!(_deltaSeconds > 0.0f))
    {
      return;
    }
    const float fade = std::exp(-m_perSecond * _deltaSeconds);
    const float drive = m_speed + m_perSecond * m_offset;
    m_offset = (m_offset + drive * _deltaSeconds) * fade;
    m_speed = (m_speed - m_perSecond * drive * _deltaSeconds) * fade;
    if (std::abs(m_offset) > m_furthest)
    {
      m_offset = std::clamp(m_offset, -m_furthest, m_furthest);
      m_speed = 0.0f;
    }
  }

  constexpr void Rest() noexcept
  {
    m_offset = 0.0f;
    m_speed = 0.0f;
  }

  [[nodiscard]] constexpr float Offset() const noexcept
  {
    return m_offset;
  }

private:
  float m_perSecond;
  float m_furthest;
  float m_offset = 0.0f;
  float m_speed = 0.0f;
};

} // namespace Game
