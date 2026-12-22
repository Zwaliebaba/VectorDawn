#include "pch.h"

#include "EffectShape.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr XMVECTORF32 DARK = {{{0.0f, 0.0f, 0.0f, 0.0f}}};
constexpr XMVECTORF32 BRIGHT = {{{1.0f, 0.5f, 0.25f, 2.0f}}};

// How far a vertex is from the line through two points.
[[nodiscard]] float XM_CALLCONV MetersFromLine(const Neuron::EffectVertex& _vertex, FXMVECTOR _from, FXMVECTOR _to)
{
  return XMVectorGetX(XMVector3LinePointDistance(_from, _to, XMLoadFloat3(&_vertex.position)));
}

[[nodiscard]] bool IsFinite(const std::vector<Neuron::EffectVertex>& _vertices)
{
  return std::ranges::all_of(
    _vertices, [](const Neuron::EffectVertex& _vertex)
    { return std::isfinite(_vertex.position.x) && std::isfinite(_vertex.position.y) && std::isfinite(_vertex.position.z); });
}

} // namespace

TEST_CLASS(EffectShapeTests)
{
public:
  TEST_METHOD(ASpindleIsEightTrianglesNoWiderThanItsRadius)
  {
    const XMVECTOR tail = XMVectorSet(1.0f, 2.0f, 3.0f, 0.0f);
    const XMVECTOR head = XMVectorSet(4.0f, 2.5f, -1.0f, 0.0f);
    std::vector<Neuron::EffectVertex> vertices;
    Game::AppendSpindle(vertices, tail, head, DARK.v, BRIGHT.v, 0.2f, 0.75f);

    Assert::IsTrue(vertices.size() == Game::SPINDLE_VERTICES);
    Assert::IsTrue(IsFinite(vertices));
    float widestMeters = 0.0f;
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      widestMeters = std::max(widestMeters, MetersFromLine(vertex, tail, head));
    }
    Assert::AreEqual(0.2f, widestMeters, 1.0e-4f);
  }

  TEST_METHOD(ASpindleIsAsWideSeenFromItsHeadAsFromItsSide)
  {
    // A bolt coming straight at the eye has to show. Its corners stand off its axis in two directions square to each other.
    const XMVECTOR tail = XMVectorZero();
    const XMVECTOR head = XMVectorSet(0.0f, 0.0f, 2.0f, 0.0f);
    std::vector<Neuron::EffectVertex> vertices;
    Game::AppendSpindle(vertices, tail, head, DARK.v, BRIGHT.v, 0.1f, 0.5f);

    float widestX = 0.0f;
    float widestY = 0.0f;
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      widestX = std::max(widestX, std::abs(vertex.position.x));
      widestY = std::max(widestY, std::abs(vertex.position.y));
    }
    Assert::IsTrue(widestX > 0.05f);
    Assert::IsTrue(widestY > 0.05f);
  }

  TEST_METHOD(ASpindleCarriesTheTailLightOnlyAtTheTail)
  {
    const XMVECTOR tail = XMVectorZero();
    const XMVECTOR head = XMVectorSet(3.0f, 0.0f, 0.0f, 0.0f);
    std::vector<Neuron::EffectVertex> vertices;
    Game::AppendSpindle(vertices, tail, head, DARK.v, BRIGHT.v, 0.1f, 0.8f);

    for (const Neuron::EffectVertex& vertex : vertices)
    {
      const bool atTail = vertex.position.x < 1.0e-5f;
      Assert::AreEqual(atTail ? 0.0f : 2.0f, vertex.light.w, 0.0f);
    }
  }

  TEST_METHOD(AShapeWithNoLengthAddsNothing)
  {
    const XMVECTOR point = XMVectorSet(5.0f, 1.0f, 5.0f, 0.0f);
    std::vector<Neuron::EffectVertex> vertices;
    Game::AppendSpindle(vertices, point, point, DARK.v, BRIGHT.v, 0.1f, 0.5f);
    Game::AppendBeam(vertices, point, point, DARK.v, BRIGHT.v, 0.1f);
    Game::AppendRing(vertices, point, XMVectorZero(), DARK.v, BRIGHT.v, 0.1f, 0.2f);
    Game::AppendRing(vertices, point, XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), DARK.v, BRIGHT.v, 0.3f, 0.2f);
    Assert::IsTrue(vertices.empty());
  }

  TEST_METHOD(ABeamIsTwoSheetsOfOneWidthFromEndToEnd)
  {
    const XMVECTOR from = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    const XMVECTOR to = XMVectorSet(0.0f, 1.0f, 10.0f, 0.0f);
    std::vector<Neuron::EffectVertex> vertices;
    Game::AppendBeam(vertices, from, to, BRIGHT.v, BRIGHT.v, 0.25f);

    Assert::IsTrue(vertices.size() == Game::BEAM_VERTICES);
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      Assert::AreEqual(0.25f, MetersFromLine(vertex, from, to), 1.0e-4f);
      Assert::IsTrue(vertex.position.z < 1.0e-4f || vertex.position.z > 10.0f - 1.0e-4f);
    }
  }

  TEST_METHOD(ARingLiesInItsPlaneBetweenItsTwoEdges)
  {
    const XMVECTOR center = XMVectorSet(2.0f, 1.0f, -3.0f, 0.0f);
    const XMVECTOR normal = XMVectorSet(0.0f, 0.0f, 4.0f, 0.0f); // not of length one, on purpose
    std::vector<Neuron::EffectVertex> vertices;
    Game::AppendRing(vertices, center, normal, DARK.v, BRIGHT.v, 0.5f, 0.8f);

    Assert::IsTrue(vertices.size() == Game::RING_VERTICES);
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      Assert::AreEqual(-3.0f, vertex.position.z, 1.0e-4f);
      const float fromCenterMeters = XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&vertex.position), center)));
      const bool inner = vertex.light.w == 0.0f;
      Assert::AreEqual(inner ? 0.5f : 0.8f, fromCenterMeters, 1.0e-4f);
    }
  }

  TEST_METHOD(ShapesAreAddedAfterWhatTheListHolds)
  {
    std::vector<Neuron::EffectVertex> vertices(3);
    Game::AppendBeam(vertices, XMVectorZero(), XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), BRIGHT.v, BRIGHT.v, 0.1f);
    Assert::IsTrue(vertices.size() == 3 + Game::BEAM_VERTICES);
    Assert::AreEqual(0.0f, vertices[0].light.w, 0.0f);
  }
};

} // namespace GameAppTests
