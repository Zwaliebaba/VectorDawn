#include "pch.h"

#include "BodyShade.h"

#include "BodyKind.h"

#include <algorithm>
#include <ranges>
#include <vector>

using namespace DirectX;

namespace Game
{

std::size_t XM_CALLCONV ShadesOf(std::span<const SoldierView> _bodies, FXMVECTOR _eyeMeters, std::span<Neuron::GroundShade> _outShades)
{
  struct Candidate
  {
    float metersFromEye = 0.0f;
    Neuron::GroundShade shade;
  };
  std::vector<Candidate> candidates;
  candidates.reserve(_bodies.size());
  for (const SoldierView& body : _bodies)
  {
    if (body.platingPoints > 0.0f)
    {
      const float radiusMeters = BodyRadiusMeters(body.kind);
      candidates.push_back(
        {.metersFromEye = XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&body.feet), _eyeMeters))),
         .shade = {.middleMeters = {body.feet.x, body.feet.y + radiusMeters, body.feet.z}, .radiusMeters = radiusMeters}});
    }
  }
  const std::size_t count = std::min(candidates.size(), _outShades.size());
  std::ranges::partial_sort(candidates, candidates.begin() + static_cast<std::ptrdiff_t>(count), {}, &Candidate::metersFromEye);
  std::ranges::transform(candidates | std::views::take(count), _outShades.begin(), &Candidate::shade);
  return count;
}

} // namespace Game
