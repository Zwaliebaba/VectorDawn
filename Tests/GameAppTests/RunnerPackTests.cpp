#include "pch.h"

#include "BodyKind.h"
#include "RunnerPack.h"
#include "SoldierCast.h"
#include "TestRig.h"
#include "Tuning.h"

#include <cmath>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr float FRAME_SECONDS = 1.0f / 60.0f;

[[nodiscard]] Game::SoldierView RunnerAt(Game::SoldierId _id, const XMFLOAT3& _feet = {},
                                         float _platingPoints = Game::RUNNER_PLATING_POINTS)
{
  return {.id = _id, .feet = _feet, .platingPoints = _platingPoints, .kind = Game::BodyKind::Runner};
}

void Advance(Game::RunnerPack& _pack, const std::vector<Game::SoldierView>& _runners, float _seconds)
{
  const long frames = std::lround(_seconds / FRAME_SECONDS);
  for (long frame = 0; frame < frames; ++frame)
  {
    _pack.Advance(FRAME_SECONDS, _runners);
  }
}

} // namespace

TEST_CLASS(RunnerPackTests)
{
public:
  TEST_METHOD(EveryRunnerShownGetsABodyAndASoldierGetsNone)
  {
    Game::RunnerPack pack(TestRunnerRig());
    std::vector<Game::SoldierView> shown{RunnerAt(4, {1.0f, 0.0f, 2.0f}), RunnerAt(5), {.id = 6, .platingPoints = 50.0f}};
    shown[0].yawRadians = 0.5f;
    pack.Advance(FRAME_SECONDS, shown);
    Assert::IsTrue(pack.Members().size() == 2);
    Assert::IsNotNull(pack.Find(4));
    Assert::IsNull(pack.Find(6));
    // The body stands at its feet.
    Assert::AreEqual(1.0f, pack.Find(4)->modelToWorld._41);
    Assert::AreEqual(2.0f, pack.Find(4)->modelToWorld._43);
    Assert::IsTrue(pack.Find(4)->glow > 0.0f);

    // A living runner that is no longer shown is gone at once.
    shown.erase(shown.begin());
    pack.Advance(FRAME_SECONDS, shown);
    Assert::IsNull(pack.Find(4));
  }

  TEST_METHOD(AWoundUpBlowIsShownOnTheBodyAndInItsLights)
  {
    Game::RunnerPack pack(TestRunnerRig());
    std::vector<Game::SoldierView> shown{RunnerAt(4)};
    Advance(pack, shown, 0.2f);
    shown[0].windUp = 1.0f;
    pack.Advance(FRAME_SECONDS, shown);
    Assert::AreEqual(1.0f, pack.Find(4)->glow);
    Assert::AreEqual(Game::RUNNER_STRIKE_LANDS_SECONDS, pack.Find(4)->animator.StrikeSeconds(), 1.0e-4f);
  }

  TEST_METHOD(AKilledRunnerFallsWhereItWasAndLiesAWhile)
  {
    Game::RunnerPack pack(TestRunnerRig());
    std::vector<Game::SoldierView> shown{RunnerAt(4, {5.0f, 0.0f, 5.0f})};
    Advance(pack, shown, 0.2f);

    const std::vector<Game::CombatEvent> events{{.kind = Game::CombatEventKind::Hit, .source = 1, .target = 4},
                                                {.kind = Game::CombatEventKind::Killed, .source = 1, .target = 4},
                                                {.kind = Game::CombatEventKind::Killed, .source = 1, .target = 9}};
    pack.Play(events);
    Assert::IsTrue(pack.Find(4)->animator.IsDead());

    // The server shows the body with no plating, and may put it anywhere: what fell stays where it fell, with its lights out.
    shown[0] = RunnerAt(4, {60.0f, 0.0f, 60.0f}, 0.0f);
    Advance(pack, shown, 0.5f);
    Assert::AreEqual(5.0f, pack.Find(4)->modelToWorld._41);
    Assert::AreEqual(0.0f, pack.Find(4)->glow);

    // No longer shown at all, it lies for a while yet.
    shown.clear();
    Advance(pack, shown, Game::CORPSE_SECONDS - 0.5f);
    Assert::IsNotNull(pack.Find(4));
    Advance(pack, shown, 1.0f);
    Assert::IsNull(pack.Find(4));
  }

  TEST_METHOD(ARunnerFirstShownDeadHasLongBeenGone)
  {
    Game::RunnerPack pack(TestRunnerRig());
    std::vector<Game::SoldierView> shown{RunnerAt(4, {5.0f, 0.0f, 5.0f}, 0.0f)};
    pack.Advance(FRAME_SECONDS, shown);
    Assert::AreEqual(1.0f, pack.Find(4)->animator.Broken());

    // One that falls here is whole first.
    shown[0] = RunnerAt(6);
    Advance(pack, shown, 0.1f);
    shown[0].platingPoints = 0.0f;
    pack.Advance(FRAME_SECONDS, shown);
    Assert::AreEqual(0.0f, pack.Find(6)->animator.Broken());
    Advance(pack, shown, 3.0f);
    Assert::AreEqual(1.0f, pack.Find(6)->animator.Broken());
  }

  TEST_METHOD(ARunnerKilledInALeapIsDrawnComingDown)
  {
    Game::RunnerPack pack(TestRunnerRig());
    std::vector<Game::SoldierView> shown{RunnerAt(4, {5.0f, 2.0f, 5.0f})};
    Advance(pack, shown, 0.2f);
    shown[0] = RunnerAt(4, {5.0f, 1.0f, 5.5f}, 0.0f);
    pack.Advance(FRAME_SECONDS, shown);
    Assert::AreEqual(1.0f, pack.Find(4)->modelToWorld._42);
    shown[0].feet = {5.0f, 0.0f, 6.0f};
    pack.Advance(FRAME_SECONDS, shown);
    Assert::AreEqual(0.0f, pack.Find(4)->modelToWorld._42);
    Assert::AreEqual(6.0f, pack.Find(4)->modelToWorld._43);

    // Out of the picture, it stays where it came down.
    shown.clear();
    Advance(pack, shown, 1.0f);
    Assert::AreEqual(0.0f, pack.Find(4)->modelToWorld._42);
  }

  TEST_METHOD(ARunnerWithoutPlatingFallsWithoutAnEventAndStandsUpWhenItIsBack)
  {
    Game::RunnerPack pack(TestRunnerRig());
    std::vector<Game::SoldierView> shown{RunnerAt(4)};
    Advance(pack, shown, 0.1f);
    shown[0].platingPoints = 0.0f;
    pack.Advance(FRAME_SECONDS, shown);
    Assert::IsTrue(pack.Find(4)->animator.IsDead());

    shown[0] = RunnerAt(4, {30.0f, 0.0f, 0.0f});
    pack.Advance(FRAME_SECONDS, shown);
    Assert::IsFalse(pack.Find(4)->animator.IsDead());
    Assert::AreEqual(30.0f, pack.Find(4)->modelToWorld._41);
  }
};

} // namespace GameAppTests
