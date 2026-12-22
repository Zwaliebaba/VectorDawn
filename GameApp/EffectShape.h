#pragma once

#include <DirectXMath.h>

#include "EffectVertex.h"

#include <cstddef>
#include <vector>

namespace Game
{

// The shapes the fight's effects are made of (ADR-025): each one adds its triangles to a list for the
// effect pipeline. They are solids and crossed sheets, not sheets turned to the camera, so making them
// needs no camera, and a spindle flying straight at the eye still shows its width.
//
// A light is red, green and blue in linear light with its cover in the fourth, as in `Neuron::EffectVertex`.

inline constexpr std::size_t SPINDLE_VERTICES = 24;
inline constexpr std::size_t BEAM_VERTICES = 12;
inline constexpr std::size_t RING_SEGMENTS = 12;
inline constexpr std::size_t RING_VERTICES = RING_SEGMENTS * 6;

/// A spindle from a tail to a head: square across, `_radiusMeters` from the middle to a corner where it
/// is widest, which is `_waist` of the way from the tail to the head, from 0 to 1. The tail carries one
/// light and the waist and the head the other. Nothing is added for a spindle with no length.
void XM_CALLCONV AppendSpindle(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _tail, DirectX::FXMVECTOR _head,
                               DirectX::FXMVECTOR _tailLight, DirectX::GXMVECTOR _headLight, float _radiusMeters, float _waist);

/// Two sheets crossed along the line from one point to another, each `_halfWidthMeters` to either side
/// of it: a streak that is as wide at one end as at the other. Nothing is added for a beam with no length.
void XM_CALLCONV AppendBeam(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _from, DirectX::FXMVECTOR _to,
                            DirectX::FXMVECTOR _fromLight, DirectX::GXMVECTOR _toLight, float _halfWidthMeters);

/// A flat ring around a point, facing along `_normal`, which need not have length one. Nothing is added
/// for a normal with no length or an outer edge inside the inner one.
void XM_CALLCONV AppendRing(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _center, DirectX::FXMVECTOR _normal,
                            DirectX::FXMVECTOR _innerLight, DirectX::GXMVECTOR _outerLight, float _innerRadiusMeters,
                            float _outerRadiusMeters);

} // namespace Game
