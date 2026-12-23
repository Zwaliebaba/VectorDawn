#include "pch.h"

#include "Arena.h"
#include "Motion.h"
#include "Random.h"
#include "Simulation.h"
#include "SiteKit.h"
#include "SoldierAi.h"
#include "Tuning.h"

#include <cstdint>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

TEST_CLASS(SiteFightTests)
{
public:
  TEST_METHOD(SoldiersComeToSeeAPlayerWhoStandsAgainstTheOutpostsBuildings)
  {
    // The soldiers have no path finding: they go around what hides their target (ADR-014). A site is
    // only fit for them when that is enough wherever the player hides in it. Each place is from the
    // middle of the pad: by the case, against the tower's foot, behind the high block, beside a hut.
    constexpr float PLACES[][2] = {{-5.0f, 3.0f}, {0.0f, -3.0f}, {0.0f, -11.0f}, {10.0f, -7.0f}};
    constexpr std::uint32_t BEARINGS = 8;
    constexpr float ARRIVE_METERS = 45.0f;
    constexpr int MOST_TICKS = 15 * Game::TICKS_PER_SECOND;

    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), {},
                            Game::PlaceKit(Game::SiteKitKind::Outpost, Game::SiteHolder::Apocrypha, 100.0f, 0.0f, 100.0f));
    const Game::SitePlacement& tower = arena.Pieces().front();
    Game::SoldierAiTuning wildShots;
    wildShots.aimErrorRadians = 1.5f; // the test is about the way there and not the fight

    for (const auto& place : PLACES)
    {
      const float xMeters = tower.xMeters + place[0];
      const float zMeters = tower.zMeters + place[1];
      for (std::uint32_t bearing = 0; bearing < BEARINGS; ++bearing)
      {
        Game::Simulation simulation(arena);
        const Game::SoldierId player = simulation.Spawn(xMeters, zMeters, 0.0f);
        const float bearingRadians = static_cast<float>(bearing) * XM_2PI / static_cast<float>(BEARINGS);
        const XMVECTOR from =
          XMVectorAdd(XMVectorSet(xMeters, 0.0f, zMeters, 0.0f), XMVectorScale(Game::FacingOf(bearingRadians), ARRIVE_METERS));
        const Game::SoldierId soldier = simulation.Spawn(XMVectorGetX(from), XMVectorGetZ(from), bearingRadians + XM_PI);
        Game::SoldierAi mind(wildShots);
        mind.SetFlank(bearing % 2 == 0 ? 1.0f : -1.0f);
        Game::Random random(0x51DE0000ULL + bearing);

        bool sawThePlayer = false;
        for (int tick = 0; tick < MOST_TICKS && !sawThePlayer; ++tick)
        {
          simulation.Restore(player);
          simulation.Command(soldier, mind.Think(simulation.World(), *simulation.Find(soldier), simulation.Find(player), random));
          simulation.Step();
          sawThePlayer = mind.Mode() == Game::SoldierAiMode::Engage;
        }
        Assert::IsTrue(sawThePlayer);
      }
    }
  }
};

} // namespace GameLogicTests
