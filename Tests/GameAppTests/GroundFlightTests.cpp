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

// A frame that the flight has: the test fails when it has none.
[[nodiscard]] Game::GroundFlightFrame FrameAt(const Game::GroundFlightDesc& _desc, std::uint32_t _frame)
{
  const std::optional<Game::GroundFlightFrame> at = Game::GroundFlightFrameOf(_desc, _frame);
  Assert::IsTrue(at.has_value());
  return at.value_or(Game::GroundFlightFrame{});
}

} // namespace

TEST_CLASS(GroundFlightTests)
{
public:
  TEST_METHOD(EveryWayCountsTheSamePlacesOnThePath)
  {
    constexpr Game::GroundFlightDesc FLIGHT{.ways = 4, .settleFrames = 5, .countedFrames = 8};
    Assert::AreEqual(52U, Game::GroundFlightFrames(FLIGHT));
    std::array<std::uint32_t, 4> counted{};
    for (std::uint32_t frame = 0; frame < Game::GroundFlightFrames(FLIGHT); ++frame)
    {
      const Game::GroundFlightFrame at = FrameAt(FLIGHT, frame);
      Assert::IsTrue(at.way < FLIGHT.ways);
      Assert::IsTrue(at.around >= 0.0f && at.around < 1.0f);
      // The same frame of every way is at the same place.
      const Game::GroundFlightFrame first = FrameAt(FLIGHT, frame % 13);
      Assert::AreEqual(first.around, at.around, 0.0f);
      Assert::AreEqual(first.counted, at.counted);
      counted[at.way] += at.counted ? 1U : 0U;
    }
    for (const std::uint32_t frames : counted)
    {
      Assert::AreEqual(8U, frames);
    }
    Assert::IsFalse(Game::GroundFlightFrameOf(FLIGHT, Game::GroundFlightFrames(FLIGHT)).has_value());
    Assert::IsFalse(Game::GroundFlightFrameOf({}, 0).has_value());
  }

  TEST_METHOD(AWaySettlesAtTheStartOfThePath)
  {
    constexpr Game::GroundFlightDesc FLIGHT{.ways = 2, .settleFrames = 3, .countedFrames = 4};
    Assert::IsFalse(FrameAt(FLIGHT, 2).counted);
    Assert::AreEqual(0.0f, FrameAt(FLIGHT, 2).around, 0.0f);
    Assert::IsTrue(FrameAt(FLIGHT, 3).counted);
    Assert::AreEqual(0.0f, FrameAt(FLIGHT, 3).around, 0.0f);
    Assert::AreEqual(0.75f, FrameAt(FLIGHT, 6).around, 0.0f);
    Assert::IsTrue(FrameAt(FLIGHT, 7).way == 1 && !FrameAt(FLIGHT, 7).counted);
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
