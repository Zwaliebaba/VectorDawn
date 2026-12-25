#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "Hud.h"
#include "HudPaint.h"
#include "Order.h"
#include "OverlayVertex.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Game
{

// The colors of the terminal's panel.
inline constexpr std::uint32_t ORDER_COLOR = Neuron::PackColor(176, 255, 64, 245);
inline constexpr std::uint32_t ORDER_TEXT_COLOR = Neuron::PackColor(236, 240, 226, 245);
inline constexpr std::uint32_t ORDER_DIM_COLOR = Neuron::PackColor(128, 138, 120, 230);

/// How long the guide says how the last order ended: four seconds.
inline constexpr std::uint16_t ORDER_ENDING_TICKS = 120;

/// How long the money counts up to what it has become when an order pays: a second and a half.
inline constexpr std::uint16_t PAY_COUNT_TICKS = 45;

/// What a site is called: its kit and its number among the sites, counted from one. `RELAY 1`.
[[nodiscard]] std::string SiteNameOf(const Arena& _arena, std::uint8_t _site);
/// An order in a few words: `CLEAR RELAY 1`.
[[nodiscard]] std::string TitleOf(const Arena& _arena, const OrderOffer& _offer);

/// Whether somebody with its feet at `_feet` is within reach of the hub's terminal. The server asks the
/// same of the same distance before it gives an order.
[[nodiscard]] bool XM_CALLCONV IsAtTerminal(const Arena& _arena, DirectX::FXMVECTOR _feet) noexcept;

/// Whether the player carries the case of a Recover order (ADR-097).
[[nodiscard]] bool IsCarryingCase(const OrderBoard& _board) noexcept;

/// Whether somebody with its feet at `_feet` is within reach of the case of a Recover order that lies somewhere. The
/// server asks the same of the same distance before it lets the case be lifted.
[[nodiscard]] bool XM_CALLCONV IsAtCase(const OrderBoard& _board, DirectX::FXMVECTOR _feet) noexcept;

/// The field of a gate stands in the gate of this island (ADR-096): always at a printer, and at a station only when its
/// generators have done their work.
[[nodiscard]] bool IsWayBackOpen(const OrderBoard& _board, SiteKitKind _kit) noexcept;

/// How many feeds of a printer are cut, or how many generators of a station run.
[[nodiscard]] std::size_t FeedsDoneOf(const OrderBoard& _board) noexcept;

/// Whether this land has a jump gate that leads anywhere (ADR-094).
[[nodiscard]] bool HasGate(const Arena& _arena) noexcept;

/// Where the order sends the player now: the site while somebody stands there, the hub once it is
/// cleared, and nowhere without an order. On an island it is the first feed that is
/// not cut or the first generator that does not run, and then the gate. With a Recover order it is the case where
/// it lies, and the hub while it is carried.
[[nodiscard]] std::optional<DirectX::XMFLOAT3> DestinationOf(const Arena& _arena, const OrderBoard& _board) noexcept;

/// Where a point of the world is in the picture.
struct ScreenMark
{
  float xPixels = 0.0f;
  float yPixels = 0.0f;
  bool isInView = false; // false when the point is off the picture or behind the camera: the mark is then at the edge nearest to it
};

/// Find a point of the world in a picture of this size. `_viewProjection` is the frame's. A point that
/// is not in view is held `_marginPixels` inside the edge, on the side to turn to.
[[nodiscard]] ScreenMark XM_CALLCONV PlaceScreenMark(DirectX::FXMMATRIX _viewProjection, DirectX::FXMVECTOR _world,
                                                     std::uint32_t _widthPixels, std::uint32_t _heightPixels, float _marginPixels) noexcept;

/// Where the mark of a place floats: over the highest block that stands within `_radiusMeters` of a point, so
/// that what the mark is for is not behind it. Over the ground where nothing stands.
[[nodiscard]] DirectX::XMFLOAT3 MarkPlaceOver(const Arena& _arena, float _xMeters, float _zMeters, float _radiusMeters) noexcept;

/// The most of a garrison shown as marks. A larger one is one mark and a number.
inline constexpr std::uint32_t MAX_STANDING_MARKS = 10;

/// What the player is told about orders outside the terminal (ADR-037, ADR-051; Design/05-hud.md): a line at the top of
/// the picture with what is asked and who still stands, the minimap, a mark over where to go with the distance to it, the
/// money (ADR-042), a banner when an order ends, and at the terminal the key that opens it. Like the HUD it makes
/// triangles and draws nothing.
class OrderGuide
{
public:
  /// `_hasIcons` is false when the overlay was made without the icons, which are then left out.
  explicit OrderGuide(bool _hasIcons = true) noexcept
    : m_hasIcons(_hasIcons)
  {
  }

  /// Take in the board once for each step of the client.
  void Step(const OrderBoard& _board) noexcept;

  /// How the last order ended, while that is being said.
  [[nodiscard]] OrderEnding Saying() const noexcept
  {
    return m_ticksLeft > 0 ? m_ending : OrderEnding::None;
  }

  /// The money to show: what the player has, or on its way up to that while an order is being paid.
  [[nodiscard]] std::uint32_t ShownMoney(const OrderBoard& _board) const noexcept;

  struct ViewDesc
  {
    DirectX::XMFLOAT4X4 viewProjection{}; // of the frame
    DirectX::XMFLOAT3 ownFeet{};          // the player's own soldier, as drawn
    float yawRadians = 0.0f;              // where the player looks
    std::uint32_t standing = 0;           // how many of the garrison still stand
    bool showsPrompt = false;             // the player is at the terminal and it is not open
  };

  /// Add the guide to an overlay for a picture of this size.
  void Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, const OrderBoard& _board, const Arena& _arena, const ViewDesc& _view,
             std::vector<Neuron::OverlayVertex>& _vertices) const;

private:
  void AddOrder(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena,
                std::uint32_t _standing) const;
  void AddMark(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena, const ViewDesc& _view,
               std::uint32_t _widthPixels, std::uint32_t _heightPixels) const;
  // The trips left, and what the player at the hub's gate is to know of it (ADR-094).
  void AddGate(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena, const ViewDesc& _view) const;
  // Which generators a soldier is shutting off, in the picture and in words (ADR-096).
  void AddRisk(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board, const Arena& _arena, const ViewDesc& _view,
               std::uint32_t _widthPixels, std::uint32_t _heightPixels) const;
  void AddBanner(HudPainter& _painter, const HudLayout& _layout, const OrderBoard& _board) const;

  bool m_hasIcons = true;
  std::uint16_t m_completed = 0;
  std::uint16_t m_failed = 0;
  std::uint16_t m_ticksLeft = 0;
  std::uint16_t m_payTicksLeft = 0; // while the money counts up
  OrderEnding m_ending = OrderEnding::None;
};

} // namespace Game
