#include "pch.h"

#include "EffectShape.h"

#include <algorithm>

namespace Game
{

namespace
{

// Shorter than this a shape has no direction to be built along.
constexpr float SHORTEST_METERS = 1.0e-4f;

void XM_CALLCONV AppendCorner(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _position, DirectX::FXMVECTOR _light)
{
  Neuron::EffectVertex vertex;
  DirectX::XMStoreFloat3(&vertex.position, _position);
  DirectX::XMStoreFloat4(&vertex.light, _light);
  _out.push_back(vertex);
}

// Two directions of length one that are square to an axis of length one and to each other.
void XM_CALLCONV SidesOf(DirectX::FXMVECTOR _axis, DirectX::XMVECTOR& _outSide, DirectX::XMVECTOR& _outUp) noexcept
{
  _outSide = DirectX::XMVector3Normalize(DirectX::XMVector3Orthogonal(_axis));
  _outUp = DirectX::XMVector3Cross(_axis, _outSide);
}

} // namespace

void XM_CALLCONV AppendSpindle(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _tail, DirectX::FXMVECTOR _head,
                               DirectX::FXMVECTOR _tailLight, DirectX::GXMVECTOR _headLight, float _radiusMeters, float _waist)
{
  const DirectX::XMVECTOR along = DirectX::XMVectorSubtract(_head, _tail);
  if (DirectX::XMVectorGetX(DirectX::XMVector3Length(along)) < SHORTEST_METERS)
  {
    return;
  }
  DirectX::XMVECTOR side;
  DirectX::XMVECTOR up;
  SidesOf(DirectX::XMVector3Normalize(along), side, up);
  side = DirectX::XMVectorScale(side, _radiusMeters);
  up = DirectX::XMVectorScale(up, _radiusMeters);

  const DirectX::XMVECTOR middle = DirectX::XMVectorLerp(_tail, _head, std::clamp(_waist, 0.0f, 1.0f));
  const DirectX::XMVECTOR right = DirectX::XMVectorAdd(middle, side);
  const DirectX::XMVECTOR above = DirectX::XMVectorAdd(middle, up);
  const DirectX::XMVECTOR left = DirectX::XMVectorSubtract(middle, side);
  const DirectX::XMVECTOR below = DirectX::XMVectorSubtract(middle, up);

  // One side of the spindle: a triangle back to the tail and one forward to the head.
  const auto appendSide = [&](DirectX::FXMVECTOR _first, DirectX::FXMVECTOR _second)
  {
    AppendCorner(_out, _tail, _tailLight);
    AppendCorner(_out, _first, _headLight);
    AppendCorner(_out, _second, _headLight);
    AppendCorner(_out, _head, _headLight);
    AppendCorner(_out, _second, _headLight);
    AppendCorner(_out, _first, _headLight);
  };
  _out.reserve(_out.size() + SPINDLE_VERTICES);
  appendSide(right, above);
  appendSide(above, left);
  appendSide(left, below);
  appendSide(below, right);
}

void XM_CALLCONV AppendBeam(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _from, DirectX::FXMVECTOR _to,
                            DirectX::FXMVECTOR _fromLight, DirectX::GXMVECTOR _toLight, float _halfWidthMeters)
{
  const DirectX::XMVECTOR along = DirectX::XMVectorSubtract(_to, _from);
  if (DirectX::XMVectorGetX(DirectX::XMVector3Length(along)) < SHORTEST_METERS)
  {
    return;
  }
  DirectX::XMVECTOR side;
  DirectX::XMVECTOR up;
  SidesOf(DirectX::XMVector3Normalize(along), side, up);

  const auto appendSheet = [&](DirectX::FXMVECTOR _across)
  {
    const DirectX::XMVECTOR fromLeft = DirectX::XMVectorSubtract(_from, _across);
    const DirectX::XMVECTOR fromRight = DirectX::XMVectorAdd(_from, _across);
    const DirectX::XMVECTOR toLeft = DirectX::XMVectorSubtract(_to, _across);
    const DirectX::XMVECTOR toRight = DirectX::XMVectorAdd(_to, _across);
    AppendCorner(_out, fromLeft, _fromLight);
    AppendCorner(_out, toLeft, _toLight);
    AppendCorner(_out, toRight, _toLight);
    AppendCorner(_out, fromLeft, _fromLight);
    AppendCorner(_out, toRight, _toLight);
    AppendCorner(_out, fromRight, _fromLight);
  };
  _out.reserve(_out.size() + BEAM_VERTICES);
  appendSheet(DirectX::XMVectorScale(side, _halfWidthMeters));
  appendSheet(DirectX::XMVectorScale(up, _halfWidthMeters));
}

void XM_CALLCONV AppendRing(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _center, DirectX::FXMVECTOR _normal,
                            DirectX::FXMVECTOR _innerLight, DirectX::GXMVECTOR _outerLight, float _innerRadiusMeters,
                            float _outerRadiusMeters)
{
  if (DirectX::XMVectorGetX(DirectX::XMVector3Length(_normal)) < SHORTEST_METERS || _outerRadiusMeters <= _innerRadiusMeters ||
      _innerRadiusMeters < 0.0f)
  {
    return;
  }
  DirectX::XMVECTOR side;
  DirectX::XMVECTOR up;
  SidesOf(DirectX::XMVector3Normalize(_normal), side, up);

  _out.reserve(_out.size() + RING_VERTICES);
  DirectX::XMVECTOR spoke = side;
  for (std::size_t segment = 0; segment < RING_SEGMENTS; ++segment)
  {
    float sine = 0.0f;
    float cosine = 1.0f;
    DirectX::XMScalarSinCos(&sine, &cosine, DirectX::XM_2PI * static_cast<float>(segment + 1) / static_cast<float>(RING_SEGMENTS));
    const DirectX::XMVECTOR nextSpoke = DirectX::XMVectorAdd(DirectX::XMVectorScale(side, cosine), DirectX::XMVectorScale(up, sine));

    const DirectX::XMVECTOR innerFirst = DirectX::XMVectorAdd(_center, DirectX::XMVectorScale(spoke, _innerRadiusMeters));
    const DirectX::XMVECTOR outerFirst = DirectX::XMVectorAdd(_center, DirectX::XMVectorScale(spoke, _outerRadiusMeters));
    const DirectX::XMVECTOR innerSecond = DirectX::XMVectorAdd(_center, DirectX::XMVectorScale(nextSpoke, _innerRadiusMeters));
    const DirectX::XMVECTOR outerSecond = DirectX::XMVectorAdd(_center, DirectX::XMVectorScale(nextSpoke, _outerRadiusMeters));
    AppendCorner(_out, innerFirst, _innerLight);
    AppendCorner(_out, outerFirst, _outerLight);
    AppendCorner(_out, outerSecond, _outerLight);
    AppendCorner(_out, innerFirst, _innerLight);
    AppendCorner(_out, outerSecond, _outerLight);
    AppendCorner(_out, innerSecond, _innerLight);
    spoke = nextSpoke;
  }
}

} // namespace Game
