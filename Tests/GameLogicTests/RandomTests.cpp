#include "pch.h"

#include "Random.h"

#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

TEST_CLASS(RandomTests)
{
public:
  TEST_METHOD(TheSameSeedGivesTheSameDraws)
  {
    Game::Random first(42);
    Game::Random second(42);
    Game::Random other(43);
    bool otherDiffers = false;
    for (int draw = 0; draw < 100; ++draw)
    {
      const std::uint32_t value = first.Next();
      Assert::AreEqual(value, second.Next());
      otherDiffers = otherDiffers || value != other.Next();
    }
    Assert::IsTrue(otherDiffers);
  }

  TEST_METHOD(TheDrawsArePinned)
  {
    // The generator is part of how a fight replays, so its output is fixed here and not left to the build.
    // The two numbers are the first draws of this class from seed 42, computed once and written down.
    Game::Random random(42);
    const std::uint32_t first = random.Next();
    const std::uint32_t second = random.Next();
    Assert::AreEqual(PINNED_FIRST, first);
    Assert::AreEqual(PINNED_SECOND, second);
  }

  TEST_METHOD(UnitAndSignedStayInTheirRangesAndCoverThem)
  {
    Game::Random random(7);
    float sum = 0.0f;
    float least = 1.0f;
    float most = -1.0f;
    for (int draw = 0; draw < 10000; ++draw)
    {
      const float unit = random.Unit();
      Assert::IsTrue(unit >= 0.0f && unit < 1.0f);
      sum += unit;
      const float value = random.Signed();
      Assert::IsTrue(value >= -1.0f && value < 1.0f);
      least = value < least ? value : least;
      most = value > most ? value : most;
    }
    Assert::AreEqual(0.5f, sum / 10000.0f, 0.02f);
    Assert::IsTrue(least < -0.99f && most > 0.99f);
  }

private:
  static constexpr std::uint32_t PINNED_FIRST = 3270867926U;
  static constexpr std::uint32_t PINNED_SECOND = 1795671209U;
};

} // namespace GameLogicTests
