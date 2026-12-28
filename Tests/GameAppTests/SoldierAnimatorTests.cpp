#include "pch.h"

#include "BonePose.h"
#include "SoldierAnimator.h"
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
constexpr float QUARTER_TURN_RADIANS = 1.57079633f;

// How far apart two stored points are.
[[nodiscard]] float ApartMeters(const XMFLOAT3& _a, const XMFLOAT3& _b)
{
  return XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&_a), XMLoadFloat3(&_b))));
}

[[nodiscard]] float DotOf(const XMFLOAT3& _a, const XMFLOAT3& _b)
{
  return XMVectorGetX(XMVector3Dot(XMLoadFloat3(&_a), XMLoadFloat3(&_b)));
}

// Where a matrix puts the origin of what it moves: its fourth row.
[[nodiscard]] XMFLOAT3 OriginOf(const XMFLOAT4X4& _matrix)
{
  return {_matrix._41, _matrix._42, _matrix._43};
}

// A point taken through a matrix.
[[nodiscard]] XMFLOAT3 XM_CALLCONV MovedBy(FXMMATRIX _matrix, const XMFLOAT3& _point)
{
  XMFLOAT3 moved;
  XMStoreFloat3(&moved, XMVector3Transform(XMLoadFloat3(&_point), _matrix));
  return moved;
}

// One minus the cosine of half the angle between two turns: zero when they are the same turn.
[[nodiscard]] float TurnBetween(const XMFLOAT4& _a, const XMFLOAT4& _b)
{
  return 1.0f - std::abs(XMVectorGetX(XMQuaternionDot(XMLoadFloat4(&_a), XMLoadFloat4(&_b))));
}

/// A soldier walked about by a test: it moves at a velocity, a frame at a time, and remembers the
/// largest change any one frame made to its pose.
struct Walker
{
  Game::SoldierAnimator animator{TestRig()};
  Game::SoldierStance stance;
  XMFLOAT3 velocity{};
  float largestHipsStepMeters = 0.0f;
  float largestTurnPerFrame = 0.0f; // one minus the cosine of half the angle; zero is no turn

  void Step(float _seconds = FRAME_SECONDS)
  {
    const Neuron::BonePose before = animator.Pose();
    XMStoreFloat3(&stance.feet, XMVectorAdd(XMLoadFloat3(&stance.feet), XMVectorScale(XMLoadFloat3(&velocity), _seconds)));
    animator.Update(_seconds, stance);
    Measure(before);
  }
  void Run(float _seconds)
  {
    const long frames = std::lround(_seconds / FRAME_SECONDS);
    for (long frame = 0; frame < frames; ++frame)
    {
      Step();
    }
  }
  void Measure(const Neuron::BonePose& _before)
  {
    const Neuron::BonePose& after = animator.Pose();
    const std::size_t hips = TestRig().Hips();
    largestHipsStepMeters = std::max(largestHipsStepMeters, ApartMeters(after[hips].translation, _before[hips].translation));
    for (std::size_t bone = 0; bone < after.size(); ++bone)
    {
      largestTurnPerFrame = std::max(largestTurnPerFrame, TurnBetween(_before[bone].rotation, after[bone].rotation));
    }
  }
  void ForgetSteps()
  {
    largestHipsStepMeters = 0.0f;
    largestTurnPerFrame = 0.0f;
  }

  // Where a bone is in the soldier model: the fourth row of its matrix.
  [[nodiscard]] XMFLOAT3 BoneAt(std::size_t _bone) const
  {
    return OriginOf(animator.BoneToModel()[_bone]);
  }
  [[nodiscard]] XMFLOAT3 BoneAt(const wchar_t* _bone) const
  {
    return BoneAt(static_cast<std::size_t>(Neuron::FindBone(TestRig().Soldier(), _bone)));
  }
  /// The way the rifle's barrel points, in the soldier model.
  [[nodiscard]] XMFLOAT3 Barrel() const
  {
    XMFLOAT3 barrel;
    XMStoreFloat3(&barrel, XMVector3TransformNormal(g_XMIdentityR2, XMLoadFloat4x4(&animator.BoneToModel()[TestRig().RifleSocket()])));
    return barrel;
  }
  [[nodiscard]] float HipsHeight() const
  {
    return animator.Pose()[TestRig().Hips()].translation.y;
  }
};

[[nodiscard]] bool SameBone(const Neuron::BoneTransform& _a, const Neuron::BoneTransform& _b)
{
  return ApartMeters(_a.translation, _b.translation) < 1.0e-6f && TurnBetween(_a.rotation, _b.rotation) < 1.0e-6f;
}

// True when every bone below the spine is where the other pose has it.
[[nodiscard]] bool SameLegs(const Neuron::BonePose& _a, const Neuron::BonePose& _b)
{
  std::vector<bool> isUpper(_a.size(), false);
  for (const std::size_t bone : TestRig().UpperBody())
  {
    isUpper[bone] = true;
  }
  for (std::size_t bone = 0; bone < _a.size(); ++bone)
  {
    if (!isUpper[bone] && !SameBone(_a[bone], _b[bone]))
    {
      return false;
    }
  }
  return true;
}

// How fast the foot that is on the ground slides along the model's Z, in meters a second, averaged over a
// run of frames. Negative is backward under the body: the foot of someone going forward.
[[nodiscard]] float PlantedFootSpeed(Walker& _walker, float _seconds)
{
  float slid = 0.0f;
  float timed = 0.0f;
  const long frames = std::lround(_seconds / FRAME_SECONDS);
  for (long frame = 0; frame < frames; ++frame)
  {
    const bool leftDown = _walker.BoneAt(L"L_Foot").y < _walker.BoneAt(L"R_Foot").y;
    const wchar_t* const foot = leftDown ? L"L_Foot" : L"R_Foot";
    const XMFLOAT3 before = _walker.BoneAt(foot);
    _walker.Step();
    const XMFLOAT3 after = _walker.BoneAt(foot);
    // Only while the same foot stays down and near the ground.
    if (before.y < 0.12f && after.y < 0.12f)
    {
      slid += after.z - before.z;
      timed += FRAME_SECONDS;
    }
  }
  Assert::IsTrue(timed > _seconds * 0.25f);
  return slid / timed;
}

} // namespace

TEST_CLASS(SoldierAnimatorTests)
{
public:
  TEST_METHOD(TheGaitIsPickedFromSpeedAndDirection)
  {
    using Game::SoldierGait;
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, 0.0f, 0.0f) == SoldierGait::Idle);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, 1.6f, 0.0f) == SoldierGait::Walk);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, Game::LIGHT_RUN_METERS_PER_SECOND, 0.0f) == SoldierGait::Run);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, Game::LIGHT_SPRINT_METERS_PER_SECOND, 0.0f) == SoldierGait::Sprint);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, -Game::LIGHT_RUN_METERS_PER_SECOND, 0.0f) == SoldierGait::RunBack);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND) == SoldierGait::StrafeRight);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, 0.0f, -Game::LIGHT_RUN_METERS_PER_SECOND) == SoldierGait::StrafeLeft);
    // The model has no diagonal: the larger part of the speed decides, and a sideways sprint is still a strafe.
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, 5.0f, 2.0f) == SoldierGait::Run);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, 2.0f, -5.0f) == SoldierGait::StrafeLeft);
    Assert::IsTrue(Game::PickGait(SoldierGait::Idle, 0.0f, Game::LIGHT_SPRINT_METERS_PER_SECOND) == SoldierGait::StrafeRight);
    Assert::IsTrue(Game::PickGait(SoldierGait::Run, std::nanf(""), 0.0f) == SoldierGait::Idle);
  }

  TEST_METHOD(ASpeedOnTheLineBetweenTwoGaitsDoesNotFlicker)
  {
    using Game::SoldierGait;
    // On each line, whichever gait the soldier is in is the one it keeps.
    for (const float line : {Game::STAND_BELOW_METERS_PER_SECOND, Game::WALK_BELOW_METERS_PER_SECOND, Game::SPRINT_ABOVE_METERS_PER_SECOND})
    {
      const SoldierGait below = Game::PickGait(SoldierGait::Idle, line - 1.0f * Game::GAIT_HYSTERESIS_METERS_PER_SECOND - 0.01f, 0.0f);
      const SoldierGait above = Game::PickGait(SoldierGait::Idle, line + 1.0f * Game::GAIT_HYSTERESIS_METERS_PER_SECOND + 0.01f, 0.0f);
      Assert::IsTrue(below != above);
      Assert::IsTrue(Game::PickGait(below, line, 0.0f) == below);
      Assert::IsTrue(Game::PickGait(above, line, 0.0f) == above);
    }
    // And the same along the diagonal between running and strafing.
    Assert::IsTrue(Game::PickGait(SoldierGait::Run, 4.0f, 4.0f) == SoldierGait::Run);
    Assert::IsTrue(Game::PickGait(SoldierGait::StrafeRight, 4.0f, 4.0f) == SoldierGait::StrafeRight);
  }

  TEST_METHOD(ASoldierThatStandsStillIdles)
  {
    Walker walker;
    Assert::IsTrue(walker.animator.Gait() == Game::SoldierGait::Idle);
    walker.Run(1.0f);
    Assert::IsTrue(walker.animator.Gait() == Game::SoldierGait::Idle);
    Assert::IsFalse(walker.animator.IsDead());
    Assert::AreEqual(0.0f, walker.animator.SightWeight(), 0.0f);
    // Standing at rest, the hips are where the model was made with them, give or take a breath.
    Assert::AreEqual(0.95f, walker.HipsHeight(), 0.03f);
  }

  TEST_METHOD(TheLegsFollowTheGroundCovered)
  {
    Walker walker;
    walker.velocity = {0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND};
    walker.Run(1.0f);
    Assert::IsTrue(walker.animator.Gait() == Game::SoldierGait::Run);
    // The foot on the ground goes backward under the body at the speed the body goes forward, so it stays
    // where it was put down. The model's own error is a millimeter or two; this allows for the frame rate.
    Assert::AreEqual(-Game::LIGHT_RUN_METERS_PER_SECOND, PlantedFootSpeed(walker, 2.0f), 0.6f);

    walker.velocity = {0.0f, 0.0f, Game::LIGHT_SPRINT_METERS_PER_SECOND};
    walker.Run(1.0f);
    Assert::IsTrue(walker.animator.Gait() == Game::SoldierGait::Sprint);
    Assert::AreEqual(-Game::LIGHT_SPRINT_METERS_PER_SECOND, PlantedFootSpeed(walker, 2.0f), 0.8f);
  }

  TEST_METHOD(BackingUpIsTheRunPlayedBackward)
  {
    Walker walker;
    walker.velocity = {0.0f, 0.0f, -Game::LIGHT_RUN_METERS_PER_SECOND};
    walker.Run(1.0f);
    Assert::IsTrue(walker.animator.Gait() == Game::SoldierGait::RunBack);
    // The planted foot now goes forward under a body that goes backward.
    Assert::AreEqual(Game::LIGHT_RUN_METERS_PER_SECOND, PlantedFootSpeed(walker, 2.0f), 0.6f);
  }

  TEST_METHOD(DirectionIsMeasuredAgainstWhereTheSoldierFaces)
  {
    // Going toward +X: a strafe to the right for a soldier that faces +Z, a run for one that faces +X,
    // and backing up for one that faces -X.
    const std::pair<float, Game::SoldierGait> cases[] = {{0.0f, Game::SoldierGait::StrafeRight},
                                                         {QUARTER_TURN_RADIANS, Game::SoldierGait::Run},
                                                         {-QUARTER_TURN_RADIANS, Game::SoldierGait::RunBack},
                                                         {2.0f * QUARTER_TURN_RADIANS, Game::SoldierGait::StrafeLeft}};
    for (const auto& [yawRadians, gait] : cases)
    {
      Walker walker;
      walker.stance.yawRadians = yawRadians;
      walker.velocity = {Game::LIGHT_RUN_METERS_PER_SECOND, 0.0f, 0.0f};
      walker.Run(0.5f);
      Assert::IsTrue(walker.animator.Gait() == gait);
    }
  }

  TEST_METHOD(AChangeOfGaitIsBlendedAndDoesNotJump)
  {
    // The hips ride lower in every gait than standing. Cut from one clip to the other and they drop the
    // whole way in a frame; blended, no frame moves them more than a small part of it.
    for (const XMFLOAT3& velocity :
         {XMFLOAT3{0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND}, XMFLOAT3{0.0f, 0.0f, -Game::LIGHT_RUN_METERS_PER_SECOND},
          XMFLOAT3{0.0f, 0.0f, Game::LIGHT_SPRINT_METERS_PER_SECOND}, XMFLOAT3{Game::LIGHT_RUN_METERS_PER_SECOND, 0.0f, 0.0f},
          XMFLOAT3{-Game::LIGHT_RUN_METERS_PER_SECOND, 0.0f, 0.0f}})
    {
      Walker walker;
      walker.Run(0.5f);
      const float standingHeight = walker.HipsHeight();
      walker.ForgetSteps();

      walker.velocity = velocity;
      walker.Run(1.0f);
      Assert::IsTrue(walker.animator.Gait() != Game::SoldierGait::Idle);
      Assert::IsTrue(standingHeight - walker.HipsHeight() > 0.06f); // the drop is real
      Assert::IsTrue(walker.largestHipsStepMeters < 0.035f);        // and it was not taken in one frame

      walker.velocity = {};
      walker.Run(1.0f);
      Assert::IsTrue(walker.animator.Gait() == Game::SoldierGait::Idle);
      Assert::AreEqual(standingHeight, walker.HipsHeight(), 0.03f);
      Assert::IsTrue(walker.largestHipsStepMeters < 0.035f);
    }
  }

  TEST_METHOD(AGaitChangedInTheMiddleOfABlendStillDoesNotJump)
  {
    // Forward, then sideways before the first blend is done, then back, then still: each change starts
    // from wherever the last one had got to.
    Walker walker;
    walker.Run(0.3f);
    const XMFLOAT3 velocities[] = {{0.0f, 0.0f, 5.5f}, {5.5f, 0.0f, 0.0f}, {0.0f, 0.0f, -5.5f}, {0.0f, 0.0f, 7.5f}, {},
                                   {-5.5f, 0.0f, 0.0f}};
    for (const XMFLOAT3& velocity : velocities)
    {
      walker.velocity = velocity;
      walker.Run(0.1f);
    }
    walker.Run(0.5f);
    Assert::IsTrue(walker.largestHipsStepMeters < 0.035f);
    // No bone turned more than about twenty degrees in a sixtieth of a second.
    Assert::IsTrue(walker.largestTurnPerFrame < 0.015f);
  }

  TEST_METHOD(GaitsHandTheStrideToEachOther)
  {
    // From a run to a sprint the legs keep their place in the stride: the foot that is down stays the
    // foot that is down. A twin that goes on running says which foot that is.
    Walker runner;
    Walker sprinter;
    runner.velocity = {0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND};
    sprinter.velocity = runner.velocity;
    runner.Run(1.0f);
    sprinter.Run(1.0f);

    sprinter.velocity = {0.0f, 0.0f, Game::LIGHT_SPRINT_METERS_PER_SECOND};
    constexpr float SHORT_FRAME_SECONDS = 0.004f;
    int frames = 0;
    const auto footGap = [](const Walker& _walker) { return _walker.BoneAt(L"L_Foot").y - _walker.BoneAt(L"R_Foot").y; };
    // Until the sprint has begun, and then on to a moment when one foot is clearly the higher.
    while (sprinter.animator.Gait() != Game::SoldierGait::Sprint || std::abs(footGap(runner)) < 0.15f)
    {
      runner.Step(SHORT_FRAME_SECONDS);
      sprinter.Step(SHORT_FRAME_SECONDS);
      Assert::IsTrue(++frames < 100);
    }
    Assert::IsTrue(std::abs(footGap(sprinter)) > 0.05f);
    Assert::IsTrue((footGap(runner) > 0.0f) == (footGap(sprinter) > 0.0f));
  }

  TEST_METHOD(ASoldierPutSomewhereElseDidNotRunThere)
  {
    Walker walker;
    walker.Run(0.2f);
    walker.stance.feet = {40.0f, 0.0f, -25.0f};
    walker.Run(0.2f);
    Assert::IsTrue(walker.animator.Gait() == Game::SoldierGait::Idle);
  }

  TEST_METHOD(ADashDoesNotSpinTheLegs)
  {
    // A dash covers ground at three times the sprint speed. The stride keeps to the pace of a sprint.
    Walker dashing;
    dashing.velocity = {0.0f, 0.0f, Game::DASH_METERS_PER_SECOND};
    dashing.Run(0.5f);
    Assert::IsTrue(dashing.animator.Gait() == Game::SoldierGait::Sprint);
    const float footSpeed = PlantedFootSpeed(dashing, 1.0f);
    Assert::IsTrue(footSpeed < 0.0f && footSpeed > -Game::LIGHT_SPRINT_METERS_PER_SECOND * 1.3f);
  }

  TEST_METHOD(AnUpdateOfNoTimeOrOfNonsenseChangesNothing)
  {
    Walker walker;
    walker.velocity = {0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND};
    walker.Run(0.5f);
    const Neuron::BonePose before = walker.animator.Pose();
    for (const float seconds : {0.0f, -1.0f, std::nanf("")})
    {
      walker.animator.Update(seconds, walker.stance);
      for (std::size_t bone = 0; bone < before.size(); ++bone)
      {
        Assert::IsTrue(SameBone(before[bone], walker.animator.Pose()[bone]));
      }
    }
    // A stall is animated as a quarter of a second, not as however long it was.
    walker.animator.Update(1000.0f, walker.stance);
    for (const Neuron::BoneTransform& bone : walker.animator.Pose())
    {
      Assert::IsTrue(std::isfinite(bone.rotation.w) && std::isfinite(bone.translation.y));
    }
  }

  TEST_METHOD(TheRifleComesUpForAShotAndStaysUpForAWhile)
  {
    Walker walker;
    walker.Run(0.2f);
    Assert::IsTrue(walker.Barrel().z < 0.9f); // at rest the rifle is carried across the body

    walker.animator.Fire();
    walker.Run(Game::SIGHT_FADE_SECONDS + 0.1f);
    Assert::AreEqual(1.0f, walker.animator.SightWeight(), 0.0f);
    Assert::IsTrue(walker.Barrel().z > 0.999f); // level, and straight ahead

    // The slower weapon fires every five ticks. The rifle does not drop between its shots.
    for (int shot = 0; shot < 6; ++shot)
    {
      walker.animator.Fire();
      for (int frame = 0; frame < 10; ++frame)
      {
        walker.Step();
        Assert::AreEqual(1.0f, walker.animator.SightWeight(), 0.0f);
      }
    }

    walker.Run(Game::SIGHT_HOLD_SECONDS + Game::SIGHT_FADE_SECONDS + 0.1f);
    Assert::AreEqual(0.0f, walker.animator.SightWeight(), 0.0f);
    Assert::IsTrue(walker.Barrel().z < 0.9f);
  }

  TEST_METHOD(TheRifleComesUpAndGoesDownWithoutAJump)
  {
    Walker walker;
    walker.Run(0.2f);
    walker.ForgetSteps();
    walker.stance.aiming = true;
    walker.Run(0.5f);
    walker.stance.aiming = false;
    walker.Run(0.5f);
    Assert::IsTrue(walker.largestTurnPerFrame < 0.015f);
  }

  TEST_METHOD(RecoilKicksAndSettles)
  {
    Walker walker;
    walker.stance.aiming = true;
    walker.Run(0.5f);
    const XMFLOAT3 settledHand = walker.BoneAt(L"R_Hand");

    walker.animator.Fire();
    walker.Step(0.03f); // about where the recoil peaks
    const XMFLOAT3 kickedHand = walker.BoneAt(L"R_Hand");
    Assert::IsTrue(ApartMeters(kickedHand, settledHand) > 0.005f);
    Assert::IsTrue(kickedHand.z < settledHand.z); // the rifle comes back into the shoulder

    walker.Run(0.2f);
    Assert::IsTrue(ApartMeters(walker.BoneAt(L"R_Hand"), settledHand) < 0.002f);
  }

  TEST_METHOD(TheSpinePitchesTheRifleToTheAim)
  {
    // ADR-007: a positive pitch looks up.
    for (const float pitchRadians : {0.25f, -0.4f, 0.7f})
    {
      Walker walker;
      walker.stance.aiming = true;
      walker.stance.pitchRadians = pitchRadians;
      walker.velocity = {0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND};
      walker.Run(1.0f);
      const XMFLOAT3 barrel = walker.Barrel();
      Assert::AreEqual(std::sin(pitchRadians), barrel.y, 0.02f);
      Assert::IsTrue(barrel.z > 0.0f && std::abs(barrel.x) < 0.02f);
      // The head goes with it, and the hips do not.
      Assert::IsTrue((walker.BoneAt(TestRig().Head()).z > 0.0f) == (pitchRadians < 0.0f));
    }
  }

  TEST_METHOD(AimingFiringAndFlinchingLeaveTheLegsToTheGait)
  {
    for (const XMFLOAT3& velocity :
         {XMFLOAT3{}, XMFLOAT3{0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND}, XMFLOAT3{Game::LIGHT_RUN_METERS_PER_SECOND, 0.0f, 0.0f}})
    {
      Walker plain;
      Walker busy;
      plain.velocity = velocity;
      busy.velocity = velocity;
      busy.stance.aiming = true;
      busy.stance.pitchRadians = 0.3f;
      for (int frame = 0; frame < 90; ++frame)
      {
        if (frame % 5 == 0)
        {
          busy.animator.Fire();
        }
        if (frame % 7 == 3)
        {
          busy.animator.Hit();
        }
        plain.Step();
        busy.Step();
        Assert::IsTrue(SameLegs(plain.animator.Pose(), busy.animator.Pose()));
      }
      // And the upper body is not the plain one.
      Assert::IsFalse(SameBone(plain.animator.Pose()[TestRig().Spine()], busy.animator.Pose()[TestRig().Spine()]));
    }
  }

  TEST_METHOD(AHitFlinchesTheHeadAndLeavesTheBarrelOnTarget)
  {
    Walker steady;
    Walker hit;
    for (Walker* walker : {&steady, &hit})
    {
      walker->stance.aiming = true;
      walker->velocity = {0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND};
      walker->Run(0.5f);
    }
    hit.animator.Hit();
    steady.Step(0.04f);
    hit.Step(0.04f);
    const std::size_t head = TestRig().Head();
    Assert::IsTrue(TurnBetween(steady.animator.Pose()[head].rotation, hit.animator.Pose()[head].rotation) > 1.0e-4f);
    Assert::IsTrue(DotOf(steady.Barrel(), hit.Barrel()) > 0.99f);

    // A tenth of a second later it is over, and a second hit starts it again.
    steady.Run(0.2f);
    hit.Run(0.2f);
    Assert::IsTrue(TurnBetween(steady.animator.Pose()[head].rotation, hit.animator.Pose()[head].rotation) < 1.0e-6f);
    hit.animator.Hit();
    steady.Step(0.04f);
    hit.Step(0.04f);
    Assert::IsTrue(TurnBetween(steady.animator.Pose()[head].rotation, hit.animator.Pose()[head].rotation) > 1.0e-4f);
  }

  TEST_METHOD(AShotKnocksTheUpperBodyTheWayItWentAndLeavesTheLegs)
  {
    Walker steady;
    Walker hit;
    for (Walker* walker : {&steady, &hit})
    {
      walker->stance.aiming = true;
      walker->velocity = {0.0f, 0.0f, Game::LIGHT_RUN_METERS_PER_SECOND};
      walker->Run(0.5f);
    }
    // From ahead, at the chest, and then the shield goes with it.
    const XMVECTOR chest = XMVectorAdd(XMLoadFloat3(&hit.stance.feet), XMVectorSet(0.1f, 1.3f, 0.0f, 0.0f));
    const XMVECTOR back = XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f);
    const std::size_t head = TestRig().Head();
    for (const bool breaks : {false, true})
    {
      hit.animator.Jolt(chest, back, Game::HIT_JOLT);
      if (breaks)
      {
        hit.animator.Jolt(chest, back, Game::SHIELD_BREAK_JOLT);
      }
      float headMeters = 0.0f;
      float muzzleMeters = 0.0f;
      for (int frame = 0; frame < 12; ++frame)
      {
        steady.Step();
        hit.Step();
        Assert::IsTrue(SameLegs(steady.animator.Pose(), hit.animator.Pose()));
        headMeters = std::max(headMeters, steady.BoneAt(head).z - hit.BoneAt(head).z);
        XMFLOAT3 steadyMuzzle{};
        XMFLOAT3 hitMuzzle{};
        XMStoreFloat3(&steadyMuzzle, steady.animator.MuzzleInModel());
        XMStoreFloat3(&hitMuzzle, hit.animator.MuzzleInModel());
        muzzleMeters = std::max(muzzleMeters, ApartMeters(steadyMuzzle, hitMuzzle));
      }
      // Far enough to be seen, and no further from the boxes a shot is tested against than armor may be.
      Assert::IsTrue(headMeters > (breaks ? 0.08f : 0.05f) && headMeters < 0.12f);
      Assert::IsTrue(muzzleMeters > (breaks ? 0.30f : 0.15f));
      steady.Run(0.4f);
      hit.Run(0.4f);
      Assert::IsTrue(ApartMeters(steady.BoneAt(head), hit.BoneAt(head)) < 0.002f);
    }
  }

  TEST_METHOD(AShotKicksTheMuzzleFurtherThanTheClipDoes)
  {
    Walker walker;
    walker.stance.aiming = true;
    walker.Run(0.5f);
    XMFLOAT3 settled{};
    XMStoreFloat3(&settled, walker.animator.MuzzleInModel());
    walker.animator.Fire();
    float furthestMeters = 0.0f;
    for (int frame = 0; frame < 10; ++frame)
    {
      walker.Step(0.01f);
      XMFLOAT3 kicked{};
      XMStoreFloat3(&kicked, walker.animator.MuzzleInModel());
      furthestMeters = std::max(furthestMeters, ApartMeters(settled, kicked));
    }
    Assert::IsTrue(furthestMeters > 0.13f && furthestMeters < 0.30f);
  }

  TEST_METHOD(AHitWhileTheRifleIsDownFlinchesTheWholeUpperBody)
  {
    Walker steady;
    Walker hit;
    steady.Run(0.3f);
    hit.Run(0.3f);
    hit.animator.Hit();
    steady.Step(0.04f);
    hit.Step(0.04f);
    const std::size_t chest = TestRig().Chest();
    Assert::IsTrue(TurnBetween(steady.animator.Pose()[chest].rotation, hit.animator.Pose()[chest].rotation) > 1.0e-5f);
    Assert::IsTrue(SameLegs(steady.animator.Pose(), hit.animator.Pose()));
  }

  TEST_METHOD(TheFallIsPickedFromTheWayTheShotWent)
  {
    Assert::IsTrue(Game::FallClipOf(0.0f, 1.0f) == Game::SoldierClip::DeathForward);
    Assert::IsTrue(Game::FallClipOf(0.0f, -1.0f) == Game::SoldierClip::Death);
    Assert::IsTrue(Game::FallClipOf(1.0f, 0.2f) == Game::SoldierClip::DeathRight);
    Assert::IsTrue(Game::FallClipOf(-1.0f, -0.2f) == Game::SoldierClip::DeathLeft);
    Assert::IsTrue(Game::FallClipOf(0.0f, 0.0f) == Game::SoldierClip::Death);
  }

  TEST_METHOD(ASoldierFallsTheWayTheShotWasGoing)
  {
    struct Case
    {
      float yawRadians;
      XMFLOAT3 shot;
      XMFLOAT3 fallsToward; // in the soldier's own model: +Z ahead, +X to its right
    };
    const Case cases[] = {{0.0f, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}},
                          {0.0f, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f}},
                          {0.0f, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}},
                          {0.0f, {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}},
                          // Facing +X, a shot toward +X comes from behind, and one toward +Z comes from its right side.
                          {QUARTER_TURN_RADIANS, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
                          {QUARTER_TURN_RADIANS, {0.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}},
                          // A shot straight down has no level direction, and the body goes backward.
                          {0.0f, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}}};
    for (const Case& fall : cases)
    {
      Walker walker;
      walker.stance.yawRadians = fall.yawRadians;
      walker.Run(0.2f);
      walker.animator.Kill(XMLoadFloat3(&fall.shot));
      Assert::IsTrue(walker.animator.IsDead());
      walker.Run(3.0f);
      const XMFLOAT3 head = walker.BoneAt(TestRig().Head());
      Assert::IsTrue(head.y < 0.55f);
      Assert::IsTrue(DotOf(head, fall.fallsToward) > 0.8f);
    }
  }

  TEST_METHOD(AFallStartsFromWhereTheBodyWasAndHoldsWhereItEnds)
  {
    Walker walker;
    walker.stance.aiming = true;
    walker.velocity = {0.0f, 0.0f, Game::LIGHT_SPRINT_METERS_PER_SECOND};
    walker.Run(0.7f);
    walker.ForgetSteps();

    const Neuron::BonePose before = walker.animator.Pose();
    walker.animator.Kill(g_XMIdentityR2);
    walker.Measure(before);
    Assert::AreEqual(0.0f, walker.largestHipsStepMeters, 1.0e-6f);
    Assert::AreEqual(0.0f, walker.largestTurnPerFrame, 1.0e-6f);
    walker.Step();
    Assert::IsTrue(walker.largestHipsStepMeters < 0.035f);
    Assert::IsTrue(walker.largestTurnPerFrame < 0.015f);

    walker.Run(3.0f);
    const Neuron::BonePose lying = walker.animator.Pose();
    walker.Run(2.0f);
    for (std::size_t bone = 0; bone < lying.size(); ++bone)
    {
      Assert::IsTrue(SameBone(lying[bone], walker.animator.Pose()[bone]));
    }
  }

  TEST_METHOD(NothingMovesTheDead)
  {
    Walker walker;
    walker.Run(0.2f);
    walker.animator.Kill(g_XMIdentityR0);
    walker.Run(3.0f);
    const Neuron::BonePose lying = walker.animator.Pose();

    walker.animator.Fire();
    walker.animator.Hit();
    walker.animator.Reload();
    walker.animator.Kill(g_XMIdentityR2); // a second death does not start a second fall
    walker.stance.aiming = true;
    walker.velocity = {0.0f, 0.0f, 5.5f};
    walker.Run(0.5f);
    for (std::size_t bone = 0; bone < lying.size(); ++bone)
    {
      Assert::IsTrue(SameBone(lying[bone], walker.animator.Pose()[bone]));
    }
  }

  TEST_METHOD(ASoldierThatIsRevivedStands)
  {
    Walker fresh;
    Walker revived;
    revived.velocity = {0.0f, 0.0f, 5.5f};
    revived.stance.aiming = true;
    revived.Run(0.5f);
    revived.animator.Kill(g_XMIdentityR2);
    revived.Run(1.0f);
    revived.animator.Revive();
    Assert::IsFalse(revived.animator.IsDead());
    Assert::IsTrue(revived.animator.Gait() == Game::SoldierGait::Idle);
    for (std::size_t bone = 0; bone < fresh.animator.Pose().size(); ++bone)
    {
      Assert::IsTrue(SameBone(fresh.animator.Pose()[bone], revived.animator.Pose()[bone]));
    }
    // It comes back somewhere else, and did not run there.
    revived.velocity = {};
    revived.stance = {.feet = {100.0f, 0.0f, 100.0f}};
    revived.Run(0.2f);
    Assert::IsTrue(revived.animator.Gait() == Game::SoldierGait::Idle);
  }

  TEST_METHOD(TheRifleIsInTheRightHand)
  {
    Walker walker;
    walker.stance.aiming = true;
    walker.velocity = {0.0f, 0.0f, 5.5f};
    walker.Run(0.6f);

    // The rifle's grip, the origin of its own space, is at the socket, and the socket is in the right hand.
    const XMFLOAT3 socket = walker.BoneAt(TestRig().RifleSocket());
    Assert::IsTrue(ApartMeters(socket, walker.BoneAt(L"R_Hand")) < 0.15f);
    Assert::IsTrue(walker.animator.RifleBoneToModel().size() == TestRig().Rifle().bones.size());

    std::vector<XMFLOAT4X4> palette;
    walker.animator.RiflePalette(XMMatrixIdentity(), palette);
    Assert::IsTrue(palette.size() == 2);
    for (const XMFLOAT4X4& matrix : palette)
    {
      Assert::IsTrue(ApartMeters(OriginOf(matrix), socket) < 1.0e-4f);
    }

    // The muzzle is the design's 56 centimeters ahead of the grip and 10 above it, along the barrel.
    XMFLOAT3 muzzle;
    XMStoreFloat3(&muzzle, walker.animator.MuzzleInModel());
    XMFLOAT3 alongRifle;
    XMStoreFloat3(&alongRifle, XMVector3Normalize(XMVectorSubtract(XMLoadFloat3(&muzzle), XMLoadFloat3(&socket))));
    Assert::AreEqual(std::sqrt(0.56f * 0.56f + 0.10f * 0.10f), ApartMeters(muzzle, socket), 1.0e-4f);
    Assert::IsTrue(DotOf(alongRifle, walker.Barrel()) > 0.98f);
    Assert::IsTrue(muzzle.z > socket.z + 0.5f);

    // The left hand is on the support grip, 27 centimeters up the barrel.
    const XMFLOAT3 supportGrip = MovedBy(XMLoadFloat4x4(&walker.animator.BoneToModel()[TestRig().RifleSocket()]), {0.0f, 0.0f, 0.27f});
    Assert::IsTrue(ApartMeters(supportGrip, walker.BoneAt(L"L_HandSocket")) < 0.01f);
  }

  TEST_METHOD(ThePalettesStandTheSoldierInTheWorld)
  {
    Walker walker;
    walker.Run(0.1f);
    const XMMATRIX world = Game::SoldierWorld(XMVectorSet(10.0f, 2.0f, -4.0f, 0.0f), QUARTER_TURN_RADIANS);
    // A yaw of a quarter turn faces +X, with the soldier's right toward -Z.
    const XMFLOAT3 ahead = MovedBy(world, {0.0f, 0.0f, 1.0f});
    const XMFLOAT3 toTheRight = MovedBy(world, {1.0f, 0.0f, 0.0f});
    Assert::AreEqual(11.0f, ahead.x, 1.0e-5f);
    Assert::AreEqual(-4.0f, ahead.z, 1.0e-5f);
    Assert::AreEqual(-5.0f, toTheRight.z, 1.0e-5f);
    Assert::AreEqual(2.0f, toTheRight.y, 1.0e-5f);

    std::vector<XMFLOAT4X4> palette;
    walker.animator.SoldierPalette(world, palette);
    Assert::IsTrue(palette.size() == 20);
    // A point on the head in the pose the mesh was made in is still near the head, in the world.
    const std::size_t head = TestRig().Head();
    const XMFLOAT3 skinned = MovedBy(XMLoadFloat4x4(&palette[head]), {0.0f, 1.56f, 0.0f});
    const XMFLOAT3 expected = MovedBy(world, walker.BoneAt(head));
    Assert::IsTrue(ApartMeters(skinned, expected) < 1.0e-4f);
    Assert::IsTrue(skinned.y > 3.3f);
  }

  TEST_METHOD(AReloadMovesTheMagazineWithTheHand)
  {
    Walker walker;
    walker.Run(0.2f);
    std::vector<XMFLOAT4X4> atRest = walker.animator.RifleBoneToModel();
    walker.animator.Reload();
    walker.Run(0.9f); // the magazine is out and on its way to the belt
    Assert::AreEqual(1.0f, walker.animator.SightWeight(), 0.0f);
    // The magazine has left the rifle: some rifle bone is somewhere else against the rifle's own root.
    const std::vector<XMFLOAT4X4>& during = walker.animator.RifleBoneToModel();
    const float apartAtRest = ApartMeters(OriginOf(atRest[1]), OriginOf(atRest[0]));
    const float apartDuring = ApartMeters(OriginOf(during[1]), OriginOf(during[0]));
    Assert::IsTrue(std::abs(apartDuring - apartAtRest) > 0.05f);

    walker.Run(1.5f + Game::SIGHT_FADE_SECONDS);
    Assert::AreEqual(0.0f, walker.animator.SightWeight(), 0.0f);
    const std::vector<XMFLOAT4X4>& after = walker.animator.RifleBoneToModel();
    Assert::AreEqual(apartAtRest, ApartMeters(OriginOf(after[1]), OriginOf(after[0])), 1.0e-4f);
  }
};

} // namespace GameAppTests
