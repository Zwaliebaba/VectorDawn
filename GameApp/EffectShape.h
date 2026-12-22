#pragma once

#include <DirectXMath.h>

#include "EffectTexture.h"
#include "EffectVertex.h"

#include <cstddef>
#include <vector>

namespace Game
{

// The shapes the fight's effects are made of (ADR-025): each one adds its triangles to a list for the
// effect pipeline. The plain ones are solids and crossed sheets, not sheets turned to the camera, so
// making them needs no camera, and a spindle flying straight at the eye still shows its width. A sheet
// shows a texture (ADR-027), and one kind of sheet is turned to the eye.
//
// A light is red, green and blue in linear light with its cover in the fourth, as in `Neuron::EffectVertex`.

inline constexpr std::size_t SPINDLE_VERTICES = 24;
inline constexpr std::size_t BEAM_VERTICES = 12;
inline constexpr std::size_t RING_SEGMENTS = 12;
inline constexpr std::size_t RING_VERTICES = RING_SEGMENTS * 6;
inline constexpr std::size_t SHEET_VERTICES = 6;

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

/// A flat sheet showing a texture: from `_center` it reaches `_right` to the texture's right edge and
/// `_up` to its top edge, and as far the other ways. The two need not be square to each other or of one
/// length. Nothing is added for a sheet with no area.
void XM_CALLCONV AppendSheet(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _center, DirectX::FXMVECTOR _right,
                             DirectX::FXMVECTOR _up, DirectX::GXMVECTOR _light, EffectTexture _texture);

/// A square sheet showing a texture, facing along `_normal`, which need not have length one:
/// `_halfSideMeters` from its middle to an edge, and turned about the normal by `_turnRadians`. Nothing is
/// added for a normal with no length or a sheet with no size.
void XM_CALLCONV AppendFlatSheet(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _center, DirectX::FXMVECTOR _normal,
                                 DirectX::FXMVECTOR _light, float _halfSideMeters, float _turnRadians, EffectTexture _texture);

/// A flat sheet turned to face `_eye`. Nothing is added when the eye is at its middle.
void XM_CALLCONV AppendFacingSheet(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _center, DirectX::FXMVECTOR _eye,
                                   DirectX::FXMVECTOR _light, float _halfSideMeters, float _turnRadians, EffectTexture _texture);

/// A flat sheet and two more showing the same texture, each square to the other two: something flat
/// that is still seen from its edge. Nothing is added where a flat sheet adds nothing.
void XM_CALLCONV AppendCrossedSheets(std::vector<Neuron::EffectVertex>& _out, DirectX::FXMVECTOR _center, DirectX::FXMVECTOR _normal,
                                     DirectX::FXMVECTOR _light, float _halfSideMeters, float _turnRadians, EffectTexture _texture);

} // namespace Game
