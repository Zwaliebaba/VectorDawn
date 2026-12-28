#include "pch.h"

#include "BodyJolt.h"
#include "KickSpring.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr XMVECTORF32 FEET = {{{10.0f, 2.0f, 20.0f, 0.0f}}};
constexpr XMVECTORF32 CHEST = {{{10.0f, 3.3f, 20.0f, 0.0f}}};
constexpr XMVECTORF32 TOWARD_X = {{{1.0f, 0.0f, 0.0f, 0.0f}}};
constexpr Game::JoltSize LEAN_ONLY = {.leanRadians = 0.1f};

// Where a jolt takes a point of the body's own model.
[[nodiscard]] XMFLOAT3 Turned(const Game::BodyJolt& _jolt, float _yawRadians, FXMVECTOR _point)
{
  XMFLOAT3 turned{};
  XMStoreFloat3(&turned, XMVector3Rotate(_point, _jolt.Turn(_yawRadians)));
  return turned;
}

} // namespace

TEST_CLASS(BodyJoltTests)
{
public:
  TEST_METHOD(AKickGoesAsFarAsItIsToldAndComesStraightBack)
  {
    Game::KickSpring spring(0.04f, 1.0f);
    spring.Kick(0.1f);
    float furthest = 0.0f;
    for (int step = 0; step < 100; ++step)
    {
      spring.Advance(0.004f);
      furthest = std::max(furthest, spring.Offset());
      Assert::IsTrue(spring.Offset() >= 0.0f);
    }
    Assert::AreEqual(0.1f, furthest, 1.0e-4f);
    Assert::AreEqual(0.0f, spring.Offset(), 1.0e-3f);
  }

  TEST_METHOD(AKickIsTheSameAtEveryFrameRate)
  {
    Game::KickSpring coarse(0.04f, 1.0f);
    Game::KickSpring fine(0.04f, 1.0f);
    coarse.Kick(0.1f);
    fine.Kick(0.1f);
    coarse.Advance(0.06f);
    for (int step = 0; step < 60; ++step)
    {
      fine.Advance(0.001f);
    }
    Assert::AreEqual(coarse.Offset(), fine.Offset(), 1.0e-5f);
  }

  TEST_METHOD(KicksAddUpToNoMoreThanTheMost)
  {
    Game::KickSpring spring(0.04f, 0.15f);
    for (int kick = 0; kick < 20; ++kick)
    {
      spring.Kick(0.1f);
      spring.Advance(0.02f);
      Assert::IsTrue(spring.Offset() <= 0.15f);
    }
    Assert::IsTrue(spring.Offset() > 0.1f);
  }

  TEST_METHOD(ABodyLeansTheWayTheShotWentHoweverItFaces)
  {
    Game::BodyJolt jolt;
    jolt.Strike(FEET, CHEST, TOWARD_X, LEAN_ONLY);
    jolt.Advance(Game::JOLT_PEAK_SECONDS);
    // Facing +Z, +X is the body's right. Facing +X it is ahead.
    const XMFLOAT3 toItsRight = Turned(jolt, 0.0f, g_XMIdentityR1);
    Assert::AreEqual(std::sin(0.1f), toItsRight.x, 1.0e-3f);
    Assert::AreEqual(0.0f, toItsRight.z, 1.0e-3f);
    const XMFLOAT3 ahead = Turned(jolt, XM_PIDIV2, g_XMIdentityR1);
    Assert::AreEqual(0.0f, ahead.x, 1.0e-3f);
    Assert::AreEqual(std::sin(0.1f), ahead.z, 1.0e-3f);
  }

  TEST_METHOD(TheSideThatIsStruckGoesBack)
  {
    // Shot along +X, on the side that is nearer to +Z: that side goes toward +X.
    Game::BodyJolt jolt;
    jolt.Strike(FEET, XMVectorAdd(CHEST, XMVectorSet(0.0f, 0.0f, 0.2f, 0.0f)), TOWARD_X, {.twistRadians = 0.3f});
    jolt.Advance(Game::JOLT_PEAK_SECONDS);
    Assert::AreEqual(std::sin(0.3f), Turned(jolt, 0.0f, g_XMIdentityR2).x, 1.0e-3f);

    Game::BodyJolt other;
    other.Strike(FEET, XMVectorAdd(CHEST, XMVectorSet(0.0f, 0.0f, -0.2f, 0.0f)), TOWARD_X, {.twistRadians = 0.3f});
    other.Advance(Game::JOLT_PEAK_SECONDS);
    Assert::AreEqual(std::sin(0.3f), Turned(other, 0.0f, XMVectorNegate(g_XMIdentityR2)).x, 1.0e-3f);
  }

  TEST_METHOD(AShotStraightDownDoesNotLeanABody)
  {
    Game::BodyJolt jolt;
    jolt.Strike(FEET, CHEST, XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f), {.leanRadians = 0.1f, .twistRadians = 0.3f});
    jolt.Advance(Game::JOLT_PEAK_SECONDS);
    Assert::AreEqual(1.0f, Turned(jolt, 0.0f, g_XMIdentityR1).y, 1.0e-6f);
    Assert::AreEqual(1.0f, Turned(jolt, 0.0f, g_XMIdentityR2).z, 1.0e-6f);
  }
};

} // namespace GameAppTests
