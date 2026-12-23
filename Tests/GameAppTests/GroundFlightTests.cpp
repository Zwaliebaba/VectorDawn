#include "pch.h"

#include "GroundFlight.h"
#include "Heightfield.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

// A moment that the flight has: the test fails when it has none.
[[nodiscard]] Game::GroundFlightFrame At(const Game::GroundFlightDesc& _desc, float _seconds)
{
  const std::optional<Game::GroundFlightFrame> at = Game::GroundFlightAt(_desc, _seconds);
  Assert::IsTrue(at.has_value());
  return at.value_or(Game::GroundFlightFrame{});
}

} // namespace

TEST_CLASS(GroundFlightTests)
{
public:
  TEST_METHOD(EveryWayGoesAlongTheSamePathInTheSameTime)
  {
    constexpr Game::GroundFlightDesc FLIGHT{.ways = 4, .settleSeconds = 0.5f, .countedSeconds = 8.0f};
    Assert::AreEqual(34.0f, Game::GroundFlightSeconds(FLIGHT), 0.0f);
    // Every eighth of a second of the flight: the same moment of every way is at the same place.
    for (std::uint32_t eighth = 0; eighth < 34 * 8; ++eighth)
    {
      const Game::GroundFlightFrame at = At(FLIGHT, static_cast<float>(eighth) / 8.0f);
      Assert::AreEqual(eighth / 68, at.way);
      Assert::IsTrue(at.around >= 0.0f && at.around < 1.0f);
      const Game::GroundFlightFrame first = At(FLIGHT, static_cast<float>(eighth % 68) / 8.0f);
      Assert::AreEqual(first.around, at.around, 1.0e-5f);
      Assert::AreEqual(first.counted, at.counted);
    }
    Assert::IsFalse(Game::GroundFlightAt(FLIGHT, 34.0f).has_value());
    Assert::IsFalse(Game::GroundFlightAt(FLIGHT, -0.1f).has_value());
    Assert::IsFalse(Game::GroundFlightAt({}, 0.0f).has_value());
  }

  TEST_METHOD(AWaySettlesAtTheStartOfThePath)
  {
    constexpr Game::GroundFlightDesc FLIGHT{.ways = 2, .settleSeconds = 1.0f, .countedSeconds = 4.0f};
    Assert::IsFalse(At(FLIGHT, 0.75f).counted);
    Assert::AreEqual(0.0f, At(FLIGHT, 0.75f).around, 0.0f);
    Assert::IsTrue(At(FLIGHT, 1.0f).counted);
    Assert::AreEqual(0.0f, At(FLIGHT, 1.0f).around, 0.0f);
    Assert::AreEqual(0.75f, At(FLIGHT, 4.0f).around, 0.0f);
    Assert::IsTrue(At(FLIGHT, 5.5f).way == 1 && !At(FLIGHT, 5.5f).counted);
    // The very end of the flight is still on the path of its last way.
    Assert::IsTrue(At(FLIGHT, 9.999999f).way == 1 && At(FLIGHT, 9.999999f).around < 1.0f);
  }

  TEST_METHOD(TheEyeCirclesTheMiddleAndLooksWhereItGoes)
  {
    // Ground of 400 m a side from the origin, level at 10 m.
    const Game::Heightfield ground = Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 10.0f);
    const Game::GroundFlightEye start = Game::GroundFlightEyeAt(ground, 0.0f);
    Assert::AreEqual(200.0f, start.positionMeters.x, 1.0e-3f);
    Assert::AreEqual(300.0f, start.positionMeters.z, 1.0e-3f);
    Assert::AreEqual(10.0f + Game::FLIGHT_HEIGHT_METERS, start.positionMeters.y, 1.0e-3f);
    // A little later it is where its yaw pointed: toward +X (ADR-007).
    const Game::GroundFlightEye next = Game::GroundFlightEyeAt(ground, 0.01f);
    const float aheadX = std::sin(start.yawRadians);
    const float aheadZ = std::cos(start.yawRadians);
    const float movedX = next.positionMeters.x - start.positionMeters.x;
    const float movedZ = next.positionMeters.z - start.positionMeters.z;
    Assert::IsTrue(movedX > 0.0f);
    Assert::IsTrue((movedX * aheadX + movedZ * aheadZ) / std::hypot(movedX, movedZ) > 0.99f);
    const Game::GroundFlightEye quarter = Game::GroundFlightEyeAt(ground, 0.25f);
    Assert::AreEqual(300.0f, quarter.positionMeters.x, 1.0e-3f);
    Assert::AreEqual(200.0f, quarter.positionMeters.z, 1.0e-3f);
  }

  TEST_METHOD(TheEyeStaysClearOfAPeakUnderIt)
  {
    // Level ground with one sharp peak of 200 m on the path, at a quarter of the way around.
    Game::Heightfield::Desc desc{.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f};
    std::vector<float> heights(std::size_t{201} * 201, 0.0f);
    heights[std::size_t{100} * 201 + 150] = 200.0f; // x = 300, z = 200
    const Game::Heightfield ground(desc, std::move(heights));
    const Game::GroundFlightEye over = Game::GroundFlightEyeAt(ground, 0.25f);
    Assert::IsTrue(over.positionMeters.y >=
                   ground.HeightMeters(over.positionMeters.x, over.positionMeters.z) + Game::FLIGHT_CLEAR_METERS - 1.0e-3f);
    Assert::IsTrue(over.positionMeters.y > 200.0f);
  }
};

} // namespace GameAppTests
