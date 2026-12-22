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

  TEST_METHOD(ASheetShowsItsWholeTextureTheRightWayUp)
  {
    std::vector<Neuron::EffectVertex> vertices;
    const XMVECTOR center = XMVectorSet(10.0f, 2.0f, 5.0f, 0.0f);
    Game::AppendSheet(vertices, center, XMVectorSet(2.0f, 0.0f, 0.0f, 0.0f), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), BRIGHT,
                      Game::EffectTexture::FlashSide);
    Assert::IsTrue(vertices.size() == Game::SHEET_VERTICES);
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      // Across the texture is along the first reach, and down it is against the second.
      Assert::AreEqual(8.0f + 4.0f * vertex.texture.x, vertex.position.x, 1.0e-5f);
      Assert::AreEqual(3.0f - 2.0f * vertex.texture.y, vertex.position.y, 1.0e-5f);
      Assert::AreEqual(5.0f, vertex.position.z, 1.0e-5f);
      Assert::IsTrue(vertex.texture.x == 0.0f || vertex.texture.x == 1.0f);
      Assert::IsTrue(vertex.texture.y == 0.0f || vertex.texture.y == 1.0f);
      Assert::AreEqual(Game::LayerOf(Game::EffectTexture::FlashSide), vertex.texture.z, 0.0f);
      Assert::AreEqual(2.0f, vertex.light.w, 0.0f);
    }
    // Two triangles that cover it once: every corner of the texture is used, and two of them twice.
    float across = 0.0f;
    float down = 0.0f;
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      across += vertex.texture.x;
      down += vertex.texture.y;
    }
    Assert::AreEqual(3.0f, across, 0.0f);
    Assert::AreEqual(3.0f, down, 0.0f);
  }

  TEST_METHOD(AFlatSheetLiesSquareToItsNormalAndIsAsLargeAsAsked)
  {
    std::vector<Neuron::EffectVertex> vertices;
    const XMVECTOR center = XMVectorSet(1.0f, 2.0f, 3.0f, 0.0f);
    const XMVECTOR normal = XMVector3Normalize(XMVectorSet(1.0f, 2.0f, -0.5f, 0.0f));
    Game::AppendFlatSheet(vertices, center, XMVectorScale(normal, 7.0f), BRIGHT, 0.5f, 1.0f, Game::EffectTexture::ShieldRipple);
    Assert::IsTrue(vertices.size() == Game::SHEET_VERTICES);
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      const XMVECTOR fromCenter = XMVectorSubtract(XMLoadFloat3(&vertex.position), center);
      Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Dot(fromCenter, normal)), 1.0e-5f);
      // A corner of a square with half a meter to each edge.
      Assert::AreEqual(std::sqrt(0.5f), XMVectorGetX(XMVector3Length(fromCenter)), 1.0e-5f);
    }
  }

  TEST_METHOD(AFacingSheetFacesTheEye)
  {
    std::vector<Neuron::EffectVertex> vertices;
    const XMVECTOR center = XMVectorSet(0.0f, 1.0f, 20.0f, 0.0f);
    const XMVECTOR eye = XMVectorSet(3.0f, 4.0f, -2.0f, 0.0f);
    Game::AppendFacingSheet(vertices, center, eye, BRIGHT, 0.3f, 0.0f, Game::EffectTexture::Glow);
    Assert::IsTrue(vertices.size() == Game::SHEET_VERTICES);
    const XMVECTOR toEye = XMVector3Normalize(XMVectorSubtract(eye, center));
    for (const Neuron::EffectVertex& vertex : vertices)
    {
      Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Dot(XMVectorSubtract(XMLoadFloat3(&vertex.position), center), toEye)), 1.0e-5f);
      Assert::AreEqual(Game::LayerOf(Game::EffectTexture::Glow), vertex.texture.z, 0.0f);
    }
    // An eye in the middle of the sheet has no side to see it from.
    Game::AppendFacingSheet(vertices, center, center, BRIGHT, 0.3f, 0.0f, Game::EffectTexture::Glow);
    Assert::IsTrue(vertices.size() == Game::SHEET_VERTICES);
  }

  TEST_METHOD(CrossedSheetsAreThreeEachSquareToTheOtherTwo)
  {
    std::vector<Neuron::EffectVertex> vertices;
    const XMVECTOR center = XMVectorSet(4.0f, 0.0f, 4.0f, 0.0f);
    Game::AppendCrossedSheets(vertices, center, XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f), BRIGHT, 0.7f, 0.4f, Game::EffectTexture::Sparks);
    Assert::IsTrue(vertices.size() == 3 * Game::SHEET_VERTICES);
    Assert::IsTrue(IsFinite(vertices));

    XMVECTOR normals[3];
    for (std::size_t sheet = 0; sheet < 3; ++sheet)
    {
      const XMVECTOR first = XMLoadFloat3(&vertices[sheet * Game::SHEET_VERTICES].position);
      const XMVECTOR second = XMLoadFloat3(&vertices[sheet * Game::SHEET_VERTICES + 1].position);
      const XMVECTOR third = XMLoadFloat3(&vertices[sheet * Game::SHEET_VERTICES + 2].position);
      normals[sheet] = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(second, first), XMVectorSubtract(third, first)));
    }
    Assert::AreEqual(1.0f, std::abs(XMVectorGetZ(normals[0])), 1.0e-5f); // the first faces along the normal
    Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Dot(normals[0], normals[1])), 1.0e-5f);
    Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Dot(normals[0], normals[2])), 1.0e-5f);
    Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Dot(normals[1], normals[2])), 1.0e-5f);
  }

  TEST_METHOD(ASheetWithNoAreaAddsNothing)
  {
    std::vector<Neuron::EffectVertex> vertices;
    const XMVECTOR center = XMVectorSet(1.0f, 1.0f, 1.0f, 0.0f);
    const XMVECTOR along = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    Game::AppendSheet(vertices, center, along, XMVectorScale(along, 3.0f), BRIGHT, Game::EffectTexture::Glow);
    Game::AppendSheet(vertices, center, along, XMVectorZero(), BRIGHT, Game::EffectTexture::Glow);
    Game::AppendFlatSheet(vertices, center, XMVectorZero(), BRIGHT, 1.0f, 0.0f, Game::EffectTexture::Glow);
    Game::AppendFlatSheet(vertices, center, along, BRIGHT, 0.0f, 0.0f, Game::EffectTexture::Glow);
    Game::AppendCrossedSheets(vertices, center, XMVectorZero(), BRIGHT, 1.0f, 0.0f, Game::EffectTexture::Glow);
    Assert::IsTrue(vertices.empty());
  }

  TEST_METHOD(APlainShapeNamesNoTexture)
  {
    std::vector<Neuron::EffectVertex> vertices;
    const XMVECTOR from = XMVectorSet(0.0f, 0.0f, 0.0f, 0.0f);
    const XMVECTOR to = XMVectorSet(0.0f, 0.0f, 2.0f, 0.0f);
    Game::AppendSpindle(vertices, from, to, DARK, BRIGHT, 0.1f, 0.5f);
    Game::AppendBeam(vertices, from, to, DARK, BRIGHT, 0.1f);
    Game::AppendRing(vertices, from, to, DARK, BRIGHT, 0.2f, 0.4f);
    Assert::IsFalse(vertices.empty());
    Assert::IsTrue(std::ranges::all_of(vertices, [](const Neuron::EffectVertex& _vertex) { return _vertex.texture.z < 0.0f; }));
  }
};

} // namespace GameAppTests
