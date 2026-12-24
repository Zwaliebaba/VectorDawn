#include "pch.h"

#include "ShadowView.h"

#include <array>
#include <cmath>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr std::uint32_t MAP_TEXELS = 2048;
constexpr XMUINT2 STILL_TEXELS{8192, 4096};
constexpr float TALLEST_METERS = 40.0f;

// The sun of the game: in the west, a little to the south and 33 degrees up.
[[nodiscard]] XMFLOAT3 Sun()
{
  XMFLOAT3 towardSun;
  XMStoreFloat3(&towardSun, XMVector3Normalize(XMVectorSet(-0.57f, 0.391f, -0.19f, 0.0f)));
  return towardSun;
}

// A place in the world through a map's matrix, the way the shaders use it: a row vector on the left.
[[nodiscard]] XMFLOAT3 XM_CALLCONV Seen(FXMVECTOR _place, const XMFLOAT4X4& _view)
{
  XMFLOAT3 seen;
  XMStoreFloat3(&seen, XMVector3Transform(_place, XMLoadFloat4x4(&_view)));
  return seen;
}

} // namespace

TEST_CLASS(ShadowViewTests)
{
public:
  TEST_METHOD(TheBoundsOfPlacesAreThoseOfTheirVertices)
  {
    const std::array<Neuron::MeshVertex, 3> vertices{
      {{.position = {1.0f, -2.0f, 3.0f}}, {.position = {-4.0f, 5.0f, 0.0f}}, {.position = {0.0f, 0.0f, 9.0f}}}};
    const std::array<DirectX::XMFLOAT3, 3> places{vertices[0].position, vertices[1].position, vertices[2].position};
    const Neuron::Bounds listed = Neuron::BoundsOf(vertices);
    const Neuron::Bounds shared = Neuron::BoundsOf(std::span<const DirectX::XMFLOAT3>(places));
    Assert::AreEqual(listed.least.x, shared.least.x);
    Assert::AreEqual(listed.least.y, shared.least.y);
    Assert::AreEqual(listed.least.z, shared.least.z);
    Assert::AreEqual(listed.most.x, shared.most.x);
    Assert::AreEqual(listed.most.y, shared.most.y);
    Assert::AreEqual(listed.most.z, shared.most.z);
    const Neuron::Bounds none = Neuron::BoundsOf(std::span<const DirectX::XMFLOAT3>());
    Assert::AreEqual(0.0f, none.least.x);
    Assert::AreEqual(0.0f, none.most.z);
  }

  TEST_METHOD(TheBoundsHoldEveryVertex)
  {
    const std::array<Neuron::MeshVertex, 3> vertices{
      {{.position = {1.0f, -2.0f, 3.0f}}, {.position = {-4.0f, 5.0f, 0.0f}}, {.position = {0.0f, 0.0f, 9.0f}}}};
    const Neuron::Bounds bounds = Neuron::BoundsOf(vertices);
    Assert::AreEqual(-4.0f, bounds.least.x);
    Assert::AreEqual(-2.0f, bounds.least.y);
    Assert::AreEqual(0.0f, bounds.least.z);
    Assert::AreEqual(1.0f, bounds.most.x);
    Assert::AreEqual(5.0f, bounds.most.y);
    Assert::AreEqual(9.0f, bounds.most.z);
  }

  TEST_METHOD(TheStillMapHoldsTheLandAroundItsMiddleWhereverThatIs)
  {
    // Level land two kilometers wide, in facets of forty meters.
    std::vector<Neuron::MeshVertex> land;
    for (int z = -25; z <= 25; ++z)
    {
      for (int x = -25; x <= 25; ++x)
      {
        land.push_back({.position = {static_cast<float>(x) * 40.0f, 0.0f, static_cast<float>(z) * 40.0f}});
      }
    }
    // Straight up as well, where there is no level direction across the sun to start from.
    for (const XMFLOAT3& sun : {Sun(), XMFLOAT3{0.0f, 1.0f, 0.0f}})
    {
      for (const XMFLOAT3& middle : {XMFLOAT3{0.0f, 2.0f, -185.0f}, XMFLOAT3{620.0f, 2.0f, 620.0f}, XMFLOAT3{-120.0f, 2.0f, -780.0f}})
      {
        const XMFLOAT4X4 view = Neuron::MakeStillShadowView(sun, middle, STILL_TEXELS, land, TALLEST_METERS);
        // Until the map is drawn again the camera is up to so far from its middle, and sees shadows this far around it.
        for (int step = 0; step < 16; ++step)
        {
          const float bearing = XM_2PI * static_cast<float>(step) / 16.0f;
          const float meters = Neuron::STILL_SHADOW_LEAVE_METERS + 90.0f;
          const XMVECTOR place = XMVectorSet(middle.x + std::sin(bearing) * meters, 0.0f, middle.z + std::cos(bearing) * meters, 1.0f);
          const XMFLOAT3 foot = Seen(place, view);
          Assert::IsTrue(std::fabs(foot.x) < 1.0f && std::fabs(foot.y) < 1.0f && foot.z > 0.0f && foot.z < 1.0f);
          // Nor is what stands there cut off, and its top is nearer the sun.
          const XMFLOAT3 top = Seen(XMVectorAdd(place, XMVectorSet(0.0f, TALLEST_METERS, 0.0f, 0.0f)), view);
          Assert::IsTrue(top.z > foot.z && top.z < 1.0f);
        }
      }
    }
  }

  TEST_METHOD(TheStillMapIsAsDeepAsTheLandInItAndNoWiderForTheLandBesideIt)
  {
    const XMFLOAT3 sun = Sun();
    const XMFLOAT3 middle{0.0f, 15.0f, 0.0f};
    const XMFLOAT4X4 shallow = Neuron::MakeStillShadowView(sun, middle, STILL_TEXELS, {}, TALLEST_METERS);
    const auto seenIn = [](const XMFLOAT4X4& _view, const XMFLOAT3& _place) { return Seen(XMLoadFloat3(&_place), _view); };
    // A place far along the sun from the middle is in line with it, and one far beside it is not.
    const XMFLOAT3 inLine{sun.x * 900.0f, 15.0f + sun.y * 900.0f, sun.z * 900.0f};
    const XMFLOAT3 behind{-sun.x * 700.0f, 15.0f - sun.y * 700.0f, -sun.z * 700.0f};
    const XMFLOAT3 beside{sun.z * 900.0f, 15.0f, -sun.x * 900.0f};
    Assert::IsTrue(seenIn(shallow, inLine).z > 1.0f);
    Assert::IsTrue(seenIn(shallow, behind).z < 0.0f);
    Assert::IsTrue(std::abs(seenIn(shallow, beside).x) > 1.0f || std::abs(seenIn(shallow, beside).y) > 1.0f);

    const std::array<Neuron::MeshVertex, 3> land{{{.position = inLine}, {.position = behind}, {.position = beside}}};
    const XMFLOAT4X4 deep = Neuron::MakeStillShadowView(sun, middle, STILL_TEXELS, land, TALLEST_METERS);
    for (const XMFLOAT3& place : {inLine, behind})
    {
      const XMFLOAT3 seen = seenIn(deep, place);
      Assert::IsTrue(seen.z >= 0.0f && seen.z <= 1.0f);
    }
    // The land beside it changed nothing, and across the map every place is where it was.
    for (const XMFLOAT3& place : {middle, inLine, beside})
    {
      Assert::AreEqual(seenIn(shallow, place).x, seenIn(deep, place).x, 1.0e-5f);
      Assert::AreEqual(seenIn(shallow, place).y, seenIn(deep, place).y, 1.0e-5f);
    }
  }

  TEST_METHOD(TheStillMapFollowsInWholeTexelsAndOnlyWhenItIsLeft)
  {
    const XMFLOAT3 middle{12.0f, 3.0f, -40.0f};
    Assert::IsFalse(Neuron::HasLeftStillShadow(middle, middle));
    Assert::IsFalse(Neuron::HasLeftStillShadow(middle, {12.0f, 90.0f, 20.0f}), L"Going up is not going away.");
    const XMFLOAT3 next{60.3f, 7.0f, 9.1f};
    Assert::IsTrue(Neuron::HasLeftStillShadow(middle, next));

    const XMVECTOR place = XMVectorSet(31.0f, 0.5f, -12.0f, 1.0f);
    const XMFLOAT3 before = Seen(place, Neuron::MakeStillShadowView(Sun(), middle, STILL_TEXELS, {}, TALLEST_METERS));
    const XMFLOAT3 after = Seen(place, Neuron::MakeStillShadowView(Sun(), next, STILL_TEXELS, {}, TALLEST_METERS));
    const float texelsAcross = (after.x - before.x) * static_cast<float>(STILL_TEXELS.x) / 2.0f;
    const float texelsUp = (after.y - before.y) * static_cast<float>(STILL_TEXELS.y) / 2.0f;
    Assert::IsTrue(std::fabs(texelsAcross) > 1.0f);
    Assert::AreEqual(std::round(texelsAcross), texelsAcross, 0.02f);
    Assert::AreEqual(std::round(texelsUp), texelsUp, 0.02f);
  }

  TEST_METHOD(WhatStandsTowardTheSunLiesOverWhatItShades)
  {
    const XMFLOAT3 sun = Sun();
    const XMVECTOR ground = XMVectorSet(12.0f, 1.0f, 30.0f, 1.0f);
    const XMVECTOR caster = XMVectorMultiplyAdd(XMVectorReplicate(20.0f), XMLoadFloat3(&sun), ground);
    for (const XMFLOAT4X4& view : {Neuron::MakeStillShadowView(sun, {12.0f, 1.0f, 30.0f}, STILL_TEXELS, {}, TALLEST_METERS),
                                   Neuron::MakeMovingShadowView(sun, {}, MAP_TEXELS)})
    {
      const XMFLOAT3 shaded = Seen(ground, view);
      const XMFLOAT3 shading = Seen(caster, view);
      Assert::AreEqual(shaded.x, shading.x, 0.0001f);
      Assert::AreEqual(shaded.y, shading.y, 0.0001f);
      Assert::IsTrue(shading.z > shaded.z);
    }
  }

  TEST_METHOD(TheMovingMapHoldsWhatTheCameraLooksAt)
  {
    Neuron::Camera camera{.positionMeters = {80.0f, 14.0f, -120.0f}, .yawRadians = 2.2f, .pitchRadians = -0.6f};
    // From the soldier in front of the camera to a fight fifty meters off.
    for (const float meters : {4.0f, 25.0f, 50.0f})
    {
      const XMVECTOR place = XMVectorAdd(XMLoadFloat3(&camera.positionMeters), XMVectorSet(std::sin(camera.yawRadians) * meters, -3.0f,
                                                                                           std::cos(camera.yawRadians) * meters, 0.0f));
      const XMFLOAT3 seen = Seen(place, Neuron::MakeMovingShadowView(Sun(), camera, MAP_TEXELS));
      Assert::IsTrue(std::fabs(seen.x) < 0.95f && std::fabs(seen.y) < 0.95f && seen.z > 0.0f && seen.z < 1.0f);
    }
  }

  TEST_METHOD(TheMovingMapFollowsInWholeTexels)
  {
    const XMVECTOR place = XMVectorSet(3.0f, 0.5f, 20.0f, 1.0f);
    const XMFLOAT3 before = Seen(place, Neuron::MakeMovingShadowView(Sun(), {}, MAP_TEXELS));
    const XMFLOAT3 after = Seen(place, Neuron::MakeMovingShadowView(Sun(), {.positionMeters = {0.731f, 0.113f, 1.377f}}, MAP_TEXELS));
    // The map is two wide, so a texel of it is two over its size.
    const float texelsAcross = (after.x - before.x) * static_cast<float>(MAP_TEXELS) / 2.0f;
    const float texelsUp = (after.y - before.y) * static_cast<float>(MAP_TEXELS) / 2.0f;
    Assert::IsTrue(std::fabs(texelsAcross) > 1.0f);
    Assert::AreEqual(std::round(texelsAcross), texelsAcross, 0.01f);
    Assert::AreEqual(std::round(texelsUp), texelsUp, 0.01f);
  }
};

} // namespace NeuronClientTests
