#include "pch.h"

#include "EffectShape.h"

#include <algorithm>

using namespace DirectX;

namespace Game
{

namespace
{

// Shorter than this a shape has no direction to be built along.
constexpr float SHORTEST_METERS = 1.0e-4f;

void XM_CALLCONV AppendCorner(std::vector<Neuron::EffectVertex>& _out, FXMVECTOR _position, FXMVECTOR _light)
{
  Neuron::EffectVertex vertex;
  XMStoreFloat3(&vertex.position, _position);
  XMStoreFloat4(&vertex.light, _light);
  _out.push_back(vertex);
}

// Two directions of length one that are square to an axis of length one and to each other.
void XM_CALLCONV SidesOf(FXMVECTOR _axis, XMVECTOR& _outSide, XMVECTOR& _outUp) noexcept
{
  _outSide = XMVector3Normalize(XMVector3Orthogonal(_axis));
  _outUp = XMVector3Cross(_axis, _outSide);
}

} // namespace

void XM_CALLCONV AppendSpindle(std::vector<Neuron::EffectVertex>& _out, FXMVECTOR _tail, FXMVECTOR _head, FXMVECTOR _tailLight,
                               GXMVECTOR _headLight, float _radiusMeters, float _waist)
{
  const XMVECTOR along = XMVectorSubtract(_head, _tail);
  if (XMVectorGetX(XMVector3Length(along)) < SHORTEST_METERS)
  {
    return;
  }
  XMVECTOR side;
  XMVECTOR up;
  SidesOf(XMVector3Normalize(along), side, up);
  side = XMVectorScale(side, _radiusMeters);
  up = XMVectorScale(up, _radiusMeters);

  const XMVECTOR middle = XMVectorLerp(_tail, _head, std::clamp(_waist, 0.0f, 1.0f));
  const XMVECTOR right = XMVectorAdd(middle, side);
  const XMVECTOR above = XMVectorAdd(middle, up);
  const XMVECTOR left = XMVectorSubtract(middle, side);
  const XMVECTOR below = XMVectorSubtract(middle, up);

  // One side of the spindle: a triangle back to the tail and one forward to the head.
  const auto appendSide = [&](FXMVECTOR _first, FXMVECTOR _second)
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

void XM_CALLCONV AppendBeam(std::vector<Neuron::EffectVertex>& _out, FXMVECTOR _from, FXMVECTOR _to, FXMVECTOR _fromLight,
                            GXMVECTOR _toLight, float _halfWidthMeters)
{
  const XMVECTOR along = XMVectorSubtract(_to, _from);
  if (XMVectorGetX(XMVector3Length(along)) < SHORTEST_METERS)
  {
    return;
  }
  XMVECTOR side;
  XMVECTOR up;
  SidesOf(XMVector3Normalize(along), side, up);

  const auto appendSheet = [&](FXMVECTOR _across)
  {
    const XMVECTOR fromLeft = XMVectorSubtract(_from, _across);
    const XMVECTOR fromRight = XMVectorAdd(_from, _across);
    const XMVECTOR toLeft = XMVectorSubtract(_to, _across);
    const XMVECTOR toRight = XMVectorAdd(_to, _across);
    AppendCorner(_out, fromLeft, _fromLight);
    AppendCorner(_out, toLeft, _toLight);
    AppendCorner(_out, toRight, _toLight);
    AppendCorner(_out, fromLeft, _fromLight);
    AppendCorner(_out, toRight, _toLight);
    AppendCorner(_out, fromRight, _fromLight);
  };
  _out.reserve(_out.size() + BEAM_VERTICES);
  appendSheet(XMVectorScale(side, _halfWidthMeters));
  appendSheet(XMVectorScale(up, _halfWidthMeters));
}

void XM_CALLCONV AppendRing(std::vector<Neuron::EffectVertex>& _out, FXMVECTOR _center, FXMVECTOR _normal, FXMVECTOR _innerLight,
                            GXMVECTOR _outerLight, float _innerRadiusMeters, float _outerRadiusMeters)
{
  if (XMVectorGetX(XMVector3Length(_normal)) < SHORTEST_METERS || _outerRadiusMeters <= _innerRadiusMeters || _innerRadiusMeters < 0.0f)
  {
    return;
  }
  XMVECTOR side;
  XMVECTOR up;
  SidesOf(XMVector3Normalize(_normal), side, up);

  _out.reserve(_out.size() + RING_VERTICES);
  XMVECTOR spoke = side;
  for (std::size_t segment = 0; segment < RING_SEGMENTS; ++segment)
  {
    float sine = 0.0f;
    float cosine = 1.0f;
    XMScalarSinCos(&sine, &cosine, XM_2PI * static_cast<float>(segment + 1) / static_cast<float>(RING_SEGMENTS));
    const XMVECTOR nextSpoke = XMVectorAdd(XMVectorScale(side, cosine), XMVectorScale(up, sine));

    const XMVECTOR innerFirst = XMVectorAdd(_center, XMVectorScale(spoke, _innerRadiusMeters));
    const XMVECTOR outerFirst = XMVectorAdd(_center, XMVectorScale(spoke, _outerRadiusMeters));
    const XMVECTOR innerSecond = XMVectorAdd(_center, XMVectorScale(nextSpoke, _innerRadiusMeters));
    const XMVECTOR outerSecond = XMVectorAdd(_center, XMVectorScale(nextSpoke, _outerRadiusMeters));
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
