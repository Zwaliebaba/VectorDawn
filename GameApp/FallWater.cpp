#include "pch.h"

#include "FallWater.h"

#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

using Neuron::MeshVertex;

// White water, its shade, and the pale water of the river (the materials WhiteWater, WhiteWaterShade and RiverLight).
constexpr std::uint32_t WHITE_COLOR = Neuron::PackColor(221, 231, 234);
constexpr std::uint32_t SHADE_COLOR = Neuron::PackColor(169, 192, 203);
constexpr std::uint32_t LIGHT_COLOR = Neuron::PackColor(143, 176, 188);

constexpr float SLAB_THICK_METERS = 0.3f;
constexpr float SHARD_REACH_METERS = 0.5f;
constexpr float SHARD_TALL_METERS = 0.75f;
constexpr std::uint32_t SHARD_SIDES = 5;

// A fall has about this many columns of slabs, each no narrower and no wider than these.
constexpr float COLUMNS_ACROSS = 11.0f;
constexpr float NARROWEST_SLAB_METERS = 1.0f;
constexpr float WIDEST_SLAB_METERS = 3.2f;
// Water that has fallen freely is faster than anything reads as a slab. This share of that speed does, within these limits.
constexpr float SHARE_OF_FREE_FALL = 0.35f;
constexpr float SLOWEST_METERS_PER_SECOND = 3.0f;
constexpr float FASTEST_METERS_PER_SECOND = 14.0f;
// From the upper edge of one slab to that of the next in its column, in slabs.
constexpr float SLABS_APART = 1.25f;
// A slab is this much of itself when it comes over the lip, and anything smaller than the least is not drawn.
constexpr float SHARE_AT_THE_LIP = 0.2f;
constexpr float LEAST_SHARE_DRAWN = 0.03f;
constexpr float SHARDS_PER_METER = 2.5f;

// The streaks of the river: flat, thin, and half under the water.
constexpr float STREAK_WIDE_METERS = 0.36f;
constexpr float STREAK_THICK_METERS = 0.12f;
constexpr float STREAKS_PER_METER = 1.2f;
// They keep off the banks by staying within this share of the river's half width, and are slower toward them.
constexpr float STREAKS_ACROSS = 0.7f;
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

[[nodiscard]] std::vector<MeshVertex> MakeSlab(std::uint32_t _colorSrgb)
{
  const float halfWide = FALL_SLAB_WIDE_METERS * 0.5f;
  const float halfThick = SLAB_THICK_METERS * 0.5f;
  // The corners of the box: below and above, each around from the left front.
  const auto corner = [&](std::uint32_t _number)
  {
    return XMVectorSet((_number & 1U) != 0 ? halfWide : -halfWide, (_number & 4U) != 0 ? 0.0f : -FALL_SLAB_TALL_METERS,
                       (_number & 2U) != 0 ? halfThick : -halfThick, 0.0f);
  };
  // Each face as four corners around it.
  const XMVECTOR inside = XMVectorSet(0.0f, -FALL_SLAB_TALL_METERS * 0.5f, 0.0f, 0.0f);
  constexpr std::array<std::array<std::uint32_t, 4>, 6> FACES{
    {{0, 4, 5, 1}, {3, 7, 6, 2}, {2, 6, 4, 0}, {1, 5, 7, 3}, {4, 6, 7, 5}, {2, 0, 1, 3}}};
  std::vector<MeshVertex> vertices;
  vertices.reserve(FACES.size() * 6);
  for (const std::array<std::uint32_t, 4>& face : FACES)
  {
    AddOutward(vertices, corner(face[0]), corner(face[1]), corner(face[2]), inside, _colorSrgb);
    AddOutward(vertices, corner(face[0]), corner(face[2]), corner(face[3]), inside, _colorSrgb);
  }
  return vertices;
}

[[nodiscard]] std::vector<MeshVertex> MakeShard()
{
  // A point over five corners, and those closed to a point below.
  const XMVECTOR tip = XMVectorSet(0.1f, SHARD_TALL_METERS, -0.08f, 0.0f);
  // The corners stand a little over the origin and the closing point at it, so that the shard is a solid with an inside.
  const XMVECTOR under = XMVectorZero();
  const XMVECTOR inside = XMVectorSet(0.0f, SHARD_TALL_METERS * 0.3f, 0.0f, 0.0f);
  const auto around = [](std::uint32_t _side)
  {
    const float turn = static_cast<float>(_side % SHARD_SIDES) * 2.0f * std::numbers::pi_v<float> / static_cast<float>(SHARD_SIDES);
    return XMVectorSet(SHARD_REACH_METERS * std::sin(turn), SHARD_TALL_METERS * 0.2f, SHARD_REACH_METERS * std::cos(turn), 0.0f);
  };
  std::vector<MeshVertex> vertices;
  vertices.reserve(std::size_t{SHARD_SIDES} * 6);
  for (std::uint32_t side = 0; side < SHARD_SIDES; ++side)
  {
    AddOutward(vertices, around(side), tip, around(side + 1), inside, WHITE_COLOR);
    AddOutward(vertices, around(side + 1), under, around(side), inside, WHITE_COLOR);
  }
  return vertices;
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

} // namespace

std::vector<MeshVertex> MakeFallPieceVertices(FallPieceKind _kind)
{
  switch (_kind)
  {
  case FallPieceKind::SlabWhite:
    return MakeSlab(WHITE_COLOR);
  case FallPieceKind::SlabShade:
    return MakeSlab(SHADE_COLOR);
  case FallPieceKind::SlabLight:
    return MakeSlab(LIGHT_COLOR);
  case FallPieceKind::Shard:
    return MakeShard();
  case FallPieceKind::StreakWhite:
    return MakeStreak(WHITE_COLOR);
  case FallPieceKind::StreakShade:
    return MakeStreak(SHADE_COLOR);
  }
  return {};
}

FallWater::FallWater(std::span<const Fall> _falls, std::span<const RiverPoint> _river)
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

  std::uint32_t number = 0;
  for (const Fall& fall : _falls)
  {
    Dice dice(++number);
    const float dropMeters = fall.lipMeters.y - fall.footMeters;
    if (dropMeters <= 0.0f || fall.halfWidthMeters <= 0.0f)
    {
      continue;
    }
    const float wideMeters = std::clamp(2.0f * fall.halfWidthMeters / COLUMNS_ACROSS, NARROWEST_SLAB_METERS, WIDEST_SLAB_METERS);
    const auto columns = static_cast<std::uint32_t>(std::max(1.0f, std::round(2.0f * fall.halfWidthMeters / wideMeters)));
    const float columnMeters = 2.0f * fall.halfWidthMeters / static_cast<float>(columns);
    const float pathMeters = std::hypot(dropMeters, fall.runMeters);
    const XMFLOAT3 way{fall.outward.x * fall.runMeters / pathMeters, -dropMeters / pathMeters,
                       fall.outward.y * fall.runMeters / pathMeters};
    const float speed = std::clamp(SHARE_OF_FREE_FALL * std::sqrt(2.0f * GRAVITY_METERS_PER_SECOND_SQUARED * dropMeters),
                                   SLOWEST_METERS_PER_SECOND, FASTEST_METERS_PER_SECOND);
    // A slab's width lies along the fall: turned so that what was +X is `along`.
    const float turn = std::atan2(-fall.along.y, fall.along.x);

    for (std::uint32_t column = 0; column < columns; ++column)
    {
      const float across = -fall.halfWidthMeters + (static_cast<float>(column) + 0.5f) * columnMeters;
      const float out = dice.Between(0.4f, 1.0f) * wideMeters;
      const float size = columnMeters / FALL_SLAB_WIDE_METERS * dice.Between(0.92f, 1.0f);
      const float tallMeters = FALL_SLAB_TALL_METERS * size;
      const auto slabs = static_cast<std::uint32_t>(std::ceil(pathMeters / (SLABS_APART * tallMeters)));
      const float loopMeters = static_cast<float>(slabs) * SLABS_APART * tallMeters;
      const float columnSpeed = speed * dice.Between(0.7f, 1.3f);
      const float columnStart = dice.Unit() * loopMeters;
      for (std::uint32_t slab = 0; slab < slabs; ++slab)
      {
        const float pick = dice.Unit();
        m_slabs.push_back({.lipMeters = {fall.lipMeters.x + fall.along.x * across + fall.outward.x * out, fall.lipMeters.y,
                                         fall.lipMeters.z + fall.along.y * across + fall.outward.y * out},
                           .way = way,
                           .pathMeters = pathMeters,
                           .loopMeters = loopMeters,
                           .startMeters = columnStart + (static_cast<float>(slab) + dice.Between(-0.2f, 0.2f)) * SLABS_APART * tallMeters,
                           .metersPerSecond = columnSpeed,
                           .size = size,
                           .turnRadians = turn,
                           .kind = pick < 0.5f    ? FallPieceKind::SlabWhite
                                   : pick < 0.82f ? FallPieceKind::SlabShade
                                                  : FallPieceKind::SlabLight});
      }
    }

    // Shards leap where the slabs land, outward and up, and fall back. Larger where the fall is.
    const float reach = std::sqrt(wideMeters);
    const auto shards = static_cast<std::uint32_t>(std::round(SHARDS_PER_METER * 2.0f * fall.halfWidthMeters));
    for (std::uint32_t shard = 0; shard < shards; ++shard)
    {
      const float across = dice.Between(-1.1f, 1.1f) * fall.halfWidthMeters;
      const float out = fall.runMeters + dice.Between(0.2f, 1.2f) * wideMeters;
      const float outSpeed = dice.Between(0.8f, 3.2f) * reach;
      const float sideSpeed = dice.Between(-1.0f, 1.0f) * reach;
      const float upSpeed = dice.Between(2.2f, 5.0f) * reach;
      const float life = 2.0f * upSpeed / GRAVITY_METERS_PER_SECOND_SQUARED;
      const float period = life + dice.Between(0.1f, 0.9f);
      m_shards.push_back({.fromMeters = {fall.lipMeters.x + fall.along.x * across + fall.outward.x * out, fall.footMeters,
                                         fall.lipMeters.z + fall.along.y * across + fall.outward.y * out},
                          .metersPerSecond = {fall.outward.x * outSpeed + fall.along.x * sideSpeed, upSpeed,
                                              fall.outward.y * outSpeed + fall.along.y * sideSpeed},
                          .lifeSeconds = life,
                          .periodSeconds = period,
                          .startSeconds = dice.Unit() * period,
                          .size = dice.Between(0.45f, 1.0f) * reach,
                          .turnsPerSecond = dice.Between(-1.5f, 1.5f)});
    }
  }
}

std::size_t FallWater::MostCopies(FallPieceKind _kind) const noexcept
{
  if (_kind == FallPieceKind::Shard)
  {
    return m_shards.size();
  }
  if (_kind == FallPieceKind::StreakWhite || _kind == FallPieceKind::StreakShade)
  {
    return static_cast<std::size_t>(std::ranges::count(m_streaks, _kind, &Streak::kind));
  }
  return static_cast<std::size_t>(std::ranges::count(m_slabs, _kind, &Slab::kind));
}

void FallWater::At(double _seconds, FallCopies& _outCopies) const
{
  for (std::vector<Neuron::MeshCopy>& copies : _outCopies)
  {
    copies.clear();
  }
  for (const Slab& slab : m_slabs)
  {
    const auto gone = static_cast<float>(std::fmod(
      _seconds * static_cast<double>(slab.metersPerSecond) + static_cast<double>(slab.startMeters), static_cast<double>(slab.loopMeters)));
    if (gone >= slab.pathMeters)
    {
      continue; // between the foot and the lip: the gap in its column
    }
    // It grows down from the lip as it comes over, and where it lands it is used up from below.
    const float tallMeters = FALL_SLAB_TALL_METERS * slab.size;
    const float share = std::min({1.0f, SHARE_AT_THE_LIP + gone / tallMeters, (slab.pathMeters - gone) / tallMeters});
    if (share < LEAST_SHARE_DRAWN)
    {
      continue;
    }
    _outCopies.at(std::to_underlying(slab.kind))
      .push_back(
        {.placeMeters = {slab.lipMeters.x + slab.way.x * gone, slab.lipMeters.y + slab.way.y * gone, slab.lipMeters.z + slab.way.z * gone},
         .scale = slab.size * share,
         .turnRadians = slab.turnRadians});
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
      const float side = streak.across * std::lerp(from.halfWidthMeters, to.halfWidthMeters, part);
      // To the side is across the way, and the streak's length, which was +X, lies along it.
      _outCopies.at(std::to_underlying(streak.kind))
        .push_back(
          {.placeMeters = {std::lerp(from.xMeters, to.xMeters, part) - wayZ * side, std::lerp(from.waterMeters, to.waterMeters, part),
                           std::lerp(from.zMeters, to.zMeters, part) + wayX * side},
           .scale = streak.size * share,
           .turnRadians = std::atan2(-wayZ, wayX)});
    }
  }
  std::vector<Neuron::MeshCopy>& shards = _outCopies.at(std::to_underlying(FallPieceKind::Shard));
  for (const Shard& shard : m_shards)
  {
    const auto since =
      static_cast<float>(std::fmod(_seconds + static_cast<double>(shard.startSeconds), static_cast<double>(shard.periodSeconds)));
    if (since >= shard.lifeSeconds)
    {
      continue; // it has landed, and waits for its next leap
    }
    const float fallen = 0.5f * GRAVITY_METERS_PER_SECOND_SQUARED * since * since;
    shards.push_back(
      {.placeMeters = {shard.fromMeters.x + shard.metersPerSecond.x * since, shard.fromMeters.y + shard.metersPerSecond.y * since - fallen,
                       shard.fromMeters.z + shard.metersPerSecond.z * since},
       .scale = shard.size * (1.0f - 0.5f * since / shard.lifeSeconds),
       .turnRadians = shard.turnsPerSecond * 2.0f * std::numbers::pi_v<float> * since});
  }
}

} // namespace Game
