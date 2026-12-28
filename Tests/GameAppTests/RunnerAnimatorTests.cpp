#include "pch.h"

#include "RunnerAnimator.h"
#include "TestRig.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr float FRAME_SECONDS = 1.0f / 60.0f;

[[nodiscard]] std::size_t Bone(const wchar_t* _name)
{
  const std::int32_t bone = Neuron::FindBone(TestRunnerRig().Mesh(), _name);
  Assert::IsTrue(bone >= 0);
  return static_cast<std::size_t>(bone);
}

[[nodiscard]] float HighestHandMeters(const Game::RunnerAnimator& _animator)
{
  return std::max(_animator.BoneToModel()[Bone(L"L_Hand")]._42, _animator.BoneToModel()[Bone(L"R_Hand")]._42);
}

// How far apart two poses are: the furthest any bone is from itself, in meters.
[[nodiscard]] float ApartMeters(const std::vector<XMFLOAT4X4>& _one, const std::vector<XMFLOAT4X4>& _other)
{
  float apart = 0.0f;
  for (std::size_t bone = 0; bone < _one.size(); ++bone)
  {
    apart =
      std::max(apart, std::hypot(_one[bone]._41 - _other[bone]._41, _one[bone]._42 - _other[bone]._42, _one[bone]._43 - _other[bone]._43));
  }
  return apart;
}

// Run straight along +Z at a speed for a while, from where the stance is.
void Run(Game::RunnerAnimator& _animator, Game::RunnerStance& _stance, float _metersPerSecond, float _seconds)
{
  const long frames = std::lround(_seconds / FRAME_SECONDS);
  for (long frame = 0; frame < frames; ++frame)
  {
    _stance.feet.z += _metersPerSecond * FRAME_SECONDS;
    _animator.Update(FRAME_SECONDS, _stance);
  }
}

} // namespace

TEST_CLASS(RunnerAnimatorTests)
{
public:
  TEST_METHOD(ItStandsUntilItsFeetMoveAndThenRuns)
  {
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerStance stance;
    Run(animator, stance, 0.0f, 0.5f);
    Assert::AreEqual(0.0f, animator.RunAmount());

    Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, 0.5f);
    Assert::AreEqual(1.0f, animator.RunAmount());

    Run(animator, stance, 0.0f, 0.5f);
    Assert::AreEqual(0.0f, animator.RunAmount());
  }

  TEST_METHOD(TheStrideFollowsTheGroundCovered)
  {
    // One cycle of Run for 3.4 m, whatever the speed, so that a planted hand does not slide.
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerStance stance;
    animator.Update(FRAME_SECONDS, stance);
    stance.feet.z += 0.85f;
    animator.Update(FRAME_SECONDS, stance);
    Assert::AreEqual(0.25f, animator.StridePhase(), 0.01f);
    stance.feet.x += 1.7f;
    animator.Update(FRAME_SECONDS, stance);
    Assert::AreEqual(0.75f, animator.StridePhase(), 0.01f);
  }

  TEST_METHOD(ARunnerPutSomewhereElseDidNotRunThere)
  {
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerStance stance;
    animator.Update(FRAME_SECONDS, stance);
    stance.feet.x += 40.0f;
    animator.Update(FRAME_SECONDS, stance);
    Assert::AreEqual(0.0f, animator.StridePhase());
    Assert::AreEqual(0.0f, animator.RunAmount());
  }

  TEST_METHOD(TheArmIsWhereTheWindUpPutsIt)
  {
    // The blow lands when the clip says it does, however many ticks the server took to wind it up.
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerStance stance;
    Run(animator, stance, 0.0f, 0.3f);
    const float restingHandMeters = HighestHandMeters(animator);

    for (int step = 1; step <= 18; ++step)
    {
      stance.windUp = static_cast<float>(step) / 19.0f;
      animator.Update(FRAME_SECONDS, stance);
      Assert::AreEqual(stance.windUp * Game::RUNNER_STRIKE_LANDS_SECONDS, animator.StrikeSeconds(), 1.0e-4f);
    }
    // At about 0.7 of the way the arm is at its highest, well over the body.
    stance.windUp = 0.7f;
    Run(animator, stance, 0.0f, 0.2f);
    Assert::IsTrue(HighestHandMeters(animator) > Game::RUNNER_HEIGHT_METERS);
    Assert::IsTrue(HighestHandMeters(animator) > restingHandMeters + 0.5f);
  }

  TEST_METHOD(AfterTheBlowTheArmComesBackInItsOwnTime)
  {
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerStance stance;
    stance.windUp = 0.95f;
    Run(animator, stance, 0.0f, 0.2f);
    stance.windUp = 0.0f;
    Run(animator, stance, 0.0f, 0.3f);
    Assert::AreEqual(0.95f * Game::RUNNER_STRIKE_LANDS_SECONDS + 0.3f, animator.StrikeSeconds(), 0.02f);
    Run(animator, stance, 0.0f, 0.5f);
    Assert::AreEqual(0.0f, animator.StrikeSeconds());
  }

  TEST_METHOD(AHitMakesItFlinchForAMoment)
  {
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerAnimator untouched(TestRunnerRig());
    Game::RunnerStance stance;
    Game::RunnerStance other;
    Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, 0.5f);
    Run(untouched, other, Game::RUNNER_METERS_PER_SECOND, 0.5f);

    animator.Hit();
    float mostApartMeters = 0.0f;
    for (int frame = 0; frame < 8; ++frame)
    {
      Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, FRAME_SECONDS);
      Run(untouched, other, Game::RUNNER_METERS_PER_SECOND, FRAME_SECONDS);
      mostApartMeters = std::max(mostApartMeters, ApartMeters(animator.BoneToModel(), untouched.BoneToModel()));
    }
    Assert::IsTrue(mostApartMeters > 0.03f);

    Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, 0.1f);
    Run(untouched, other, Game::RUNNER_METERS_PER_SECOND, 0.1f);
    Assert::IsTrue(ApartMeters(animator.BoneToModel(), untouched.BoneToModel()) < 1.0e-4f);
  }

  TEST_METHOD(AShotKnocksItOffItsLineForAMoment)
  {
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerAnimator untouched(TestRunnerRig());
    Game::RunnerStance stance;
    Game::RunnerStance other;
    Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, 0.5f);
    Run(untouched, other, Game::RUNNER_METERS_PER_SECOND, 0.5f);

    animator.Jolt(XMVectorAdd(XMLoadFloat3(&stance.feet), XMVectorSet(0.2f, 0.6f, 0.0f, 0.0f)), XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f),
                  Game::RUNNER_HIT_JOLT);
    float mostApartMeters = 0.0f;
    for (int frame = 0; frame < 8; ++frame)
    {
      Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, FRAME_SECONDS);
      Run(untouched, other, Game::RUNNER_METERS_PER_SECOND, FRAME_SECONDS);
      mostApartMeters = std::max(mostApartMeters, ApartMeters(animator.BoneToModel(), untouched.BoneToModel()));
    }
    Assert::IsTrue(mostApartMeters > 0.10f && mostApartMeters < 0.35f);
    Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, 0.4f);
    Run(untouched, other, Game::RUNNER_METERS_PER_SECOND, 0.4f);
    Assert::IsTrue(ApartMeters(animator.BoneToModel(), untouched.BoneToModel()) < 2.0e-3f);
  }

  TEST_METHOD(KilledItFallsApartAndLiesStill)
  {
    Game::RunnerAnimator animator(TestRunnerRig());
    Game::RunnerStance stance;
    Run(animator, stance, Game::RUNNER_METERS_PER_SECOND, 0.5f);
    const std::vector<XMFLOAT4X4> running = animator.BoneToModel();

    animator.Kill();
    Assert::IsTrue(animator.IsDead());
    // The fall starts from the pose the body was in, without a jump.
    Assert::IsTrue(ApartMeters(animator.BoneToModel(), running) < 1.0e-4f);

    Run(animator, stance, 0.0f, 1.2f);
    const std::vector<XMFLOAT4X4> fallen = animator.BoneToModel();
    // The slabs come apart: the head ends far from where it ran, and low.
    Assert::IsTrue(ApartMeters(fallen, running) > 0.5f);
    Assert::IsTrue(fallen[Bone(L"Head")]._42 < 0.5f);

    animator.Hit();
    stance.windUp = 0.5f;
    Run(animator, stance, 3.0f, 0.5f);
    Assert::IsTrue(ApartMeters(animator.BoneToModel(), fallen) < 1.0e-4f);

    animator.Revive();
    Assert::IsFalse(animator.IsDead());
    Assert::IsTrue(animator.BoneToModel()[Bone(L"Head")]._42 > 0.4f);
  }

  TEST_METHOD(ThePaletteHasAMatrixForEveryBone)
  {
    const Game::RunnerAnimator animator(TestRunnerRig());
    std::vector<XMFLOAT4X4> palette;
    animator.Palette(Game::RunnerWorld(XMVectorSet(3.0f, 1.0f, -2.0f, 0.0f), 0.5f), palette);
    Assert::IsTrue(palette.size() == TestRunnerRig().Mesh().bones.size());
  }
};

} // namespace GameAppTests
