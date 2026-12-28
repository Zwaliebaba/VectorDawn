#include "pch.h"

#include "BodyShade.h"

#include <array>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

TEST_CLASS(BodyShadeTests)
{
  TEST_METHOD(WhoStandsShadesTheGroundAndWhoHasFallenDoesNot)
  {
    const std::vector<Game::SoldierView> bodies{
      {.id = 1, .feet = {0.0f, 2.0f, 5.0f}, .platingPoints = 100.0f},
      {.id = 2, .feet = {0.0f, 2.0f, 3.0f}, .platingPoints = 0.0f},
      {.id = 3, .feet = {0.0f, 2.0f, 2.0f}, .platingPoints = 10.0f, .kind = Game::BodyKind::Runner},
    };
    std::array<Neuron::GroundShade, Neuron::MAX_GROUND_SHADES> shades{};
    Assert::IsTrue(Game::ShadesOf(bodies, XMVectorZero(), shades) == 2);
    // The nearer first, each lying on the ground its body stands on.
    Assert::AreEqual(2.0f, shades[0].middleMeters.z);
    Assert::AreEqual(2.0f + shades[0].radiusMeters, shades[0].middleMeters.y);
    Assert::IsTrue(shades[0].radiusMeters > shades[1].radiusMeters);
  }

  TEST_METHOD(TheNearestAreKeptWhenThereAreTooMany)
  {
    std::vector<Game::SoldierView> bodies;
    bodies.reserve(30);
    for (int body = 0; body < 30; ++body)
    {
      bodies.push_back(
        {.id = static_cast<Game::SoldierId>(body + 1), .feet = {0.0f, 0.0f, 30.0f - static_cast<float>(body)}, .platingPoints = 1.0f});
    }
    std::array<Neuron::GroundShade, 4> shades{};
    Assert::IsTrue(Game::ShadesOf(bodies, XMVectorZero(), shades) == 4);
    Assert::AreEqual(1.0f, shades[0].middleMeters.z);
    Assert::AreEqual(4.0f, shades[3].middleMeters.z);
  }
};

} // namespace GameAppTests
