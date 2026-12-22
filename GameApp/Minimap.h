#pragma once

#include "Arena.h"
#include "Hud.h"
#include "HudPaint.h"
#include "Order.h"

#include <DirectXMath.h>

namespace Game
{

/// How far the minimap reaches from the player to its edge.
inline constexpr float MINIMAP_REACH_METERS = 100.0f;

/// Add the minimap at the top right (ADR-051): the ground around the player, north up, with the player in the middle
/// as an arrow, the hub, the site of the order that is out, and the other sites. Never an enemy. The hub and
/// the order's site wait at the edge while they are farther than it reaches.
///
/// The overlay's picture has to be `MakeGroundRelief` of the arena's ground.
void AddMinimap(HudPainter& _painter, const HudLayout& _layout, const Arena& _arena, const OrderBoard& _board,
                const DirectX::XMFLOAT3& _ownFeet, float _yawRadians);

} // namespace Game
