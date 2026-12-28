#include "pch.h"

#include "FallWater.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

using Neuron::MeshVertex;

// White water and its shade (the materials WhiteWater and WhiteWaterShade).
constexpr std::uint32_t WHITE_COLOR = Neuron::PackColor(221, 231, 234);
constexpr std::uint32_t SHADE_COLOR = Neuron::PackColor(169, 192, 203);

// A fall of 4.6 m to either side has pieces of a size of one, and the far one, with 17, almost the largest.
constexpr float SCALE_OF_NO_WIDTH = 0.35f;
constexpr float SCALE_PER_HALF_WIDTH_METER = 0.14f;
constexpr float SMALLEST_SCALE = 0.7f;
constexpr float LARGEST_SCALE = 3.0f;
// A fall has a pool where it lands this near the pool a river starts with, across the ground and up.
constexpr float POOL_WITHIN_METERS = 8.0f;
constexpr float POOL_WITHIN_HEIGHT_METERS = 1.5f;
// Anything smaller than this share of itself is not drawn.
constexpr float LEAST_SHARE_DRAWN = 0.03f;

// The streaks of the river: flat, thin, and half under the water.
constexpr float STREAK_WIDE_METERS = 0.36f;
constexpr float STREAK_THICK_METERS = 0.12f;
constexpr float STREAKS_PER_METER = 1.2f;
// They keep off the banks by staying within this share of the river's half width, and are slower toward them.
constexpr float STREAKS_ACROSS = 0.7f;
// In the pool, which is far wider than the river, they keep to the current through its middle. Foam drifts on the rest.
constexpr float WIDEST_CURRENT_METERS = 12.0f;
constexpr float SLOWER_AT_THE_BANKS = 0.55f;
constexpr float SLOWEST_STREAK_METERS_PER_SECOND = 1.6f;
constexpr float FASTEST_STREAK_METERS_PER_SECOND = 2.8f;
// A streak grows over this far where the river starts and is gone over this far where it ends.
constexpr float STREAK_COMES_OVER_METERS = 4.0f;

// Numbers from 0 to 1 that are the same on every machine, which the standard's distributions are not.
class Dice
{
public:
  explicit Dice(std::uint32_t _seed) noexcept
    : m_state(_seed * 2654435761U + 0x9E3779B9U)
  {
  }

  [[nodiscard]] float Unit() noexcept
  {
    m_state ^= m_state << 13U;
    m_state ^= m_state >> 17U;
    m_state ^= m_state << 5U;
    return static_cast<float>(m_state >> 8U) / 16777216.0f;
  }

  [[nodiscard]] float Between(float _from, float _to) noexcept
  {
    return _from + (_to - _from) * Unit();
  }

private:
  std::uint32_t m_state;
};

void XM_CALLCONV AddTriangle(std::vector<MeshVertex>& _vertices, FXMVECTOR _first, FXMVECTOR _second, FXMVECTOR _third,
                             std::uint32_t _colorSrgb)
{
  const XMVECTOR normal = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(_second, _first), XMVectorSubtract(_third, _first)));
  for (const XMVECTOR corner : {_first, _second, _third})
  {
    MeshVertex& vertex = _vertices.emplace_back();
    XMStoreFloat3(&vertex.position, corner);
    XMStoreFloat3(&vertex.normal, normal);
    vertex.colorSrgb = _colorSrgb;
  }
}

// The same, with its corners in whichever order faces away from `_inside`.
void XM_CALLCONV AddOutward(std::vector<MeshVertex>& _vertices, FXMVECTOR _first, FXMVECTOR _second, FXMVECTOR _third, GXMVECTOR _inside,
                            std::uint32_t _colorSrgb)
{
  const XMVECTOR normal = XMVector3Cross(XMVectorSubtract(_second, _first), XMVectorSubtract(_third, _first));
  if (XMVectorGetX(XMVector3Dot(normal, XMVectorSubtract(_first, _inside))) >= 0.0f)
  {
    AddTriangle(_vertices, _first, _second, _third, _colorSrgb);
  }
  else
  {
    AddTriangle(_vertices, _first, _third, _second, _colorSrgb);
  }
}

[[nodiscard]] std::vector<MeshVertex> MakeStreak(std::uint32_t _colorSrgb)
{
  // Six corners around at the height of the water, long along X, closed to a point a little above and one below.
  const float halfLong = RIVER_STREAK_LONG_METERS * 0.5f;
  const float halfWide = STREAK_WIDE_METERS * 0.5f;
  const std::array<XMVECTOR, 6> around{XMVectorSet(halfLong, 0.0f, 0.0f, 0.0f),
                                       XMVectorSet(halfLong * 0.4f, 0.0f, halfWide, 0.0f),
                                       XMVectorSet(-halfLong * 0.5f, 0.0f, halfWide * 0.8f, 0.0f),
                                       XMVectorSet(-halfLong, 0.0f, 0.0f, 0.0f),
                                       XMVectorSet(-halfLong * 0.4f, 0.0f, -halfWide, 0.0f),
                                       XMVectorSet(halfLong * 0.5f, 0.0f, -halfWide * 0.8f, 0.0f)};
  const XMVECTOR above = XMVectorSet(halfLong * 0.15f, STREAK_THICK_METERS * 0.5f, 0.0f, 0.0f);
  const XMVECTOR below = XMVectorSet(0.0f, -STREAK_THICK_METERS * 0.5f, 0.0f, 0.0f);
  const XMVECTOR inside = XMVectorZero();
  std::vector<MeshVertex> vertices;
  vertices.reserve(around.size() * 6);
  for (std::size_t corner = 0; corner < around.size(); ++corner)
  {
    const XMVECTOR next = around.at((corner + 1) % around.size());
    AddOutward(vertices, around.at(corner), above, next, inside, _colorSrgb);
    AddOutward(vertices, next, below, around.at(corner), inside, _colorSrgb);
  }
  return vertices;
}

[[nodiscard]] bool ComesDown(const Fall& _fall) noexcept
{
  return _fall.lipMeters.y > _fall.footMeters && _fall.halfWidthMeters > 0.0f;
}

} // namespace

std::vector<MeshVertex> MakeFallPieceVertices(FallPieceKind _kind)
{
  switch (_kind)
  {
  case FallPieceKind::StreakWhite:
    return MakeStreak(WHITE_COLOR);
  case FallPieceKind::StreakShade:
    return MakeStreak(SHADE_COLOR);
  }
  return {};
}

float FallScaleOf(const Fall& _fall) noexcept
{
  return std::clamp(SCALE_OF_NO_WIDTH + SCALE_PER_HALF_WIDTH_METER * _fall.halfWidthMeters, SMALLEST_SCALE, LARGEST_SCALE);
}

std::vector<Neuron::Cascade> CascadesOf(std::span<const Fall> _falls, std::span<const RiverPoint> _river)
{
  std::vector<Neuron::Cascade> cascades;
  cascades.reserve(_falls.size());
  for (const Fall& fall : _falls)
  {
    if (!ComesDown(fall))
    {
      continue;
    }
    Neuron::Cascade& cascade = cascades.emplace_back(Neuron::Cascade{.lipMeters = fall.lipMeters,
                                                                     .halfWidthMeters = fall.halfWidthMeters,
                                                                     .along = fall.along,
                                                                     .outward = fall.outward,
                                                                     .runMeters = fall.runMeters,
                                                                     .footMeters = fall.footMeters,
                                                                     .poolMeters = fall.footMeters,
                                                                     .scale = FallScaleOf(fall)});
    if (_river.empty())
    {
      continue;
    }
    const RiverPoint& start = _river.front();
    const float apartMeters = std::hypot(fall.lipMeters.x + fall.outward.x * fall.runMeters - start.xMeters,
                                         fall.lipMeters.z + fall.outward.y * fall.runMeters - start.zMeters);
    if (apartMeters <= start.halfWidthMeters + POOL_WITHIN_METERS &&
        std::abs(start.waterMeters - fall.footMeters) <= POOL_WITHIN_HEIGHT_METERS)
    {
      cascade.poolMeters = start.waterMeters;
      cascade.hasPool = 1.0f;
    }
  }
  return cascades;
}

FallWater::FallWater(std::span<const RiverPoint> _river)
{
  if (_river.size() >= 2)
  {
    m_river.assign(_river.begin(), _river.end());
    m_riverMeters.reserve(m_river.size());
    float meters = 0.0f;
    for (std::size_t point = 0; point < m_river.size(); ++point)
    {
      if (point > 0)
      {
        meters += std::hypot(m_river[point].xMeters - m_river[point - 1].xMeters, m_river[point].zMeters - m_river[point - 1].zMeters);
      }
      m_riverMeters.push_back(meters);
    }
    Dice dice(0x51EA7U);
    const auto streaks = static_cast<std::uint32_t>(std::round(STREAKS_PER_METER * meters));
    m_streaks.reserve(streaks);
    for (std::uint32_t streak = 0; streak < streaks; ++streak)
    {
      const float across = dice.Between(-1.0f, 1.0f);
      m_streaks.push_back({.startMeters = dice.Unit() * meters,
                           .metersPerSecond = dice.Between(SLOWEST_STREAK_METERS_PER_SECOND, FASTEST_STREAK_METERS_PER_SECOND) *
                                              (1.0f - SLOWER_AT_THE_BANKS * across * across),
                           .across = across * STREAKS_ACROSS,
                           .size = dice.Between(0.6f, 1.7f),
                           .kind = dice.Unit() < 0.6f ? FallPieceKind::StreakWhite : FallPieceKind::StreakShade});
    }
  }
}

std::size_t FallWater::MostCopies(FallPieceKind _kind) const noexcept
{
  return static_cast<std::size_t>(std::ranges::count(m_streaks, _kind, &Streak::kind));
}

void FallWater::At(double _seconds, FallCopies& _outCopies) const
{
  for (std::vector<Neuron::MeshCopy>& copies : _outCopies)
  {
    copies.clear();
  }
  if (!m_streaks.empty())
  {
    const float riverMeters = m_riverMeters.back();
    for (const Streak& streak : m_streaks)
    {
      const auto gone =
        static_cast<float>(std::fmod(_seconds * static_cast<double>(streak.metersPerSecond) + static_cast<double>(streak.startMeters),
                                     static_cast<double>(riverMeters)));
      const float share = std::min({1.0f, gone / STREAK_COMES_OVER_METERS, (riverMeters - gone) / STREAK_COMES_OVER_METERS});
      if (share < LEAST_SHARE_DRAWN)
      {
        continue;
      }
      // Between which two points of the river it is, and how far from the first to the second.
      const std::size_t next = std::clamp<std::size_t>(
        static_cast<std::size_t>(std::ranges::upper_bound(m_riverMeters, gone) - m_riverMeters.begin()), 1, m_river.size() - 1);
      const RiverPoint& from = m_river[next - 1];
      const RiverPoint& to = m_river[next];
      const float piece = m_riverMeters[next] - m_riverMeters[next - 1];
      if (piece <= 0.0f)
      {
        continue;
      }
      const float part = (gone - m_riverMeters[next - 1]) / piece;
      const float wayX = (to.xMeters - from.xMeters) / piece;
      const float wayZ = (to.zMeters - from.zMeters) / piece;
      const float side = streak.across * std::min(std::lerp(from.halfWidthMeters, to.halfWidthMeters, part), WIDEST_CURRENT_METERS);
      // To the side is across the way, and the streak's length, which was +X, lies along it.
      _outCopies.at(std::to_underlying(streak.kind))
        .push_back(
          {.placeMeters = {std::lerp(from.xMeters, to.xMeters, part) - wayZ * side, std::lerp(from.waterMeters, to.waterMeters, part),
                           std::lerp(from.zMeters, to.zMeters, part) + wayX * side},
           .scale = streak.size * share,
           .turnRadians = std::atan2(-wayZ, wayX)});
    }
  }
}

} // namespace Game
