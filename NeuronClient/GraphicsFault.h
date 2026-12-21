#pragma once

#include "WindowsHeaders.h"

#include <stdexcept>

namespace Neuron
{

/// A Direct3D or DXGI call that failed. The renderer does not recover from one in the MVP (ADR-012):
/// it is reported and the program ends.
class GraphicsFault : public std::runtime_error
{
public:
  GraphicsFault(const char* _what, HRESULT _result)
    : std::runtime_error(_what),
      m_result(_result)
  {
  }

  [[nodiscard]] HRESULT Result() const noexcept
  {
    return m_result;
  }

private:
  HRESULT m_result;
};

/// Throw a GraphicsFault naming `_what` when `_result` is a failure.
inline void RequireSuccess(HRESULT _result, const char* _what)
{
  if (FAILED(_result))
  {
    throw GraphicsFault(_what, _result);
  }
}

} // namespace Neuron
