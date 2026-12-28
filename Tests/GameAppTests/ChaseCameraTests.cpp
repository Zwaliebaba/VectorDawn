#include "pch.h"

#include "ChaseCamera.h"

#include "Box.h"
#include "Motion.h"
#include "SoldierShape.h"

#include <cmath>
#include <initializer_list>
#include <optional>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr float FEET_X_METERS = 100.0f;
constexpr float FEET_Z_METERS = 100.0f;
const XMVECTORF32 FEET = {{{FEET_X_METERS, 0.0f, FEET_Z_METERS, 0.0f}}};

Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), std::move(_cover)};
}

Game::SoldierView XM_CALLCONV SoldierAt(FXMVECTOR _feet)
{
  Game::SoldierView soldier;
  soldier.id = 2;
  XMStoreFloat3(&soldier.feet, _feet);
  soldier.platingPoints = 110.0f;
  return soldier;
}

// The way a shot leaves, as the server works it out from the facing and the aim's offsets.
XMVECTOR XM_CALLCONV ShotDirection(const Game::ChaseView& _view, const Game::CrosshairAim& _aim)
{
  return Game::AimOf(_view.yawRadians + _aim.yawOffsetRadians, _view.pitchRadians + _aim.pitchOffsetRadians);
}

// How far a line passes from a point.
float XM_CALLCONV MissMeters(FXMVECTOR _from, FXMVECTOR _direction, const XMFLOAT3& _point)
{
  return XMVectorGetX(XMVector3LinePointDistance(_from, XMVectorAdd(_from, _direction), XMLoadFloat3(&_point)));
}

// How far apart two stored points are.
float ApartMeters(const XMFLOAT3& _a, const XMFLOAT3& _b)
{
  return XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&_a), XMLoadFloat3(&_b))));
}

// Where a soldier's feet are when its chest is on the crosshair's line, `_meters` along it. The line
// runs above a head's height, so such a soldier stands a little off the ground, which no box minds.
constexpr float CHEST_METERS = 1.0f;
XMVECTOR XM_CALLCONV ChestOnTheLine(const Game::ChaseView& _view, float _meters)
{
  const XMVECTOR look = Game::AimOf(_view.yawRadians, _view.pitchRadians);
  return XMVectorSubtract(XMVectorAdd(XMLoadFloat3(&_view.pivotMeters), XMVectorScale(look, _meters)),
                          XMVectorSet(0.0f, CHEST_METERS, 0.0f, 0.0f));
}

} // namespace

TEST_CLASS(ChaseCameraTests)
{
public:
  TEST_METHOD(TheCameraSitsBehindTheRightShoulderAndLooksTheSameWay)
  {
    const Game::Arena arena = LevelArena();
    const Game::ChaseView view = Game::PlaceChaseCamera(arena, FEET, 0.0f, 0.0f);
    // Facing +Z: right is +X, behind is -Z.
    Assert::AreEqual(FEET_X_METERS + Game::CHASE_SHOULDER_METERS, view.eyeMeters.x, 1.0e-4f);
    Assert::AreEqual(Game::CHASE_PIVOT_HEIGHT_METERS, view.eyeMeters.y, 1.0e-4f);
    Assert::AreEqual(FEET_Z_METERS - Game::CHASE_DISTANCE_METERS, view.eyeMeters.z, 1.0e-4f);

    // Turned a quarter to the right, facing +X: right is -Z, behind is -X.
    const Game::ChaseView turned = Game::PlaceChaseCamera(arena, FEET, 1.5707963f, 0.0f);
    Assert::AreEqual(FEET_X_METERS - Game::CHASE_DISTANCE_METERS, turned.eyeMeters.x, 1.0e-4f);
    Assert::AreEqual(FEET_Z_METERS - Game::CHASE_SHOULDER_METERS, turned.eyeMeters.z, 1.0e-4f);

    // Looking down swings the camera up and over, around the pivot.
    const Game::ChaseView down = Game::PlaceChaseCamera(arena, FEET, 0.0f, -0.5f);
    Assert::IsTrue(down.eyeMeters.y > view.eyeMeters.y + 1.0f);
    Assert::AreEqual(Game::CHASE_DISTANCE_METERS, ApartMeters(down.eyeMeters, down.pivotMeters), 1.0e-4f);
  }

  TEST_METHOD(TheGroundAndTheCoverPushTheCameraIn)
  {
    // Looking up from level ground would put the camera under it.
    const Game::ChaseView up = Game::PlaceChaseCamera(LevelArena(), FEET, 0.0f, 1.0f);
    Assert::IsTrue(up.eyeMeters.y > 0.1f);
    Assert::IsTrue(ApartMeters(up.eyeMeters, up.pivotMeters) < Game::CHASE_DISTANCE_METERS);

    // A wall a meter behind the soldier.
    const Game::Arena walled = LevelArena({{.min = {90.0f, 0.0f, 97.0f}, .max = {110.0f, 4.0f, 99.0f}}});
    const Game::ChaseView view = Game::PlaceChaseCamera(walled, FEET, 0.0f, 0.0f);
    Assert::AreEqual(99.0f + Game::CHASE_CLEARANCE_METERS, view.eyeMeters.z, 1.0e-3f);

    // With its back against the wall the camera still keeps a little distance from the pivot.
    const Game::ChaseView pressed = Game::PlaceChaseCamera(walled, XMVectorSet(100.0f, 0.0f, 99.4f, 0.0f), 0.0f, 0.0f);
    Assert::AreEqual(Game::CHASE_NEAREST_METERS, ApartMeters(pressed.eyeMeters, pressed.pivotMeters), 1.0e-3f);
  }

  TEST_METHOD(AShotGoesToWhatIsUnderTheCrosshair)
  {
    const Game::Arena arena = LevelArena();
    // At every range a soldier stands exactly under the crosshair, which is well aside of where the player's own soldier faces.
    for (const float rangeMeters : {4.0f, 10.0f, 25.0f, 60.0f, 110.0f})
    {
      const Game::ChaseView view = Game::PlaceChaseCamera(arena, FEET, 0.3f, 0.0f);
      const XMVECTOR look = Game::AimOf(view.yawRadians, view.pitchRadians);
      const XMVECTOR targetFeet = ChestOnTheLine(view, rangeMeters);
      const std::vector<Game::SoldierView> others{SoldierAt(targetFeet)};

      const Game::CrosshairAim aim = Game::AimThroughCrosshair(arena, view, FEET, others);
      Assert::IsTrue(aim.onSoldier);
      const XMVECTOR from = Game::ShotOriginAt(FEET);
      // The shot as the server will fire it lands in the soldier, and where the player was looking.
      const bool lands = Game::RayBoxMeters(from, ShotDirection(view, aim), 150.0f, Game::BodyAt(targetFeet)).has_value() ||
                         Game::RayBoxMeters(from, ShotDirection(view, aim), 150.0f, Game::HeadAt(targetFeet)).has_value();
      Assert::IsTrue(lands);
      Assert::IsTrue(MissMeters(from, ShotDirection(view, aim), aim.pointMeters) < 0.02f);
      // Along the camera's own direction it would have passed the soldier by.
      Assert::IsFalse(Game::RayBoxMeters(from, look, 150.0f, Game::BodyAt(targetFeet)).has_value());
    }
  }

  TEST_METHOD(ARunnerIsAimedAtWhereItIsAndNotWhereASoldierWouldBe)
  {
    const Game::Arena arena = LevelArena();
    const XMVECTOR runnerFeet = XMVectorSet(100.0f, 0.0f, 115.0f, 0.0f);
    Game::SoldierView runner = SoldierAt(runnerFeet);
    runner.kind = Game::BodyKind::Runner;
    const std::vector<Game::SoldierView> others{runner};

    // Looking level over it, at the height of a soldier's chest: nothing is under the crosshair.
    const Game::ChaseView over = Game::PlaceChaseCamera(arena, FEET, 0.0f, 0.0f);
    Assert::IsFalse(Game::AimThroughCrosshair(arena, over, FEET, others).onSoldier);

    // Looking down at the middle of it: it is, and the shot as the server will fire it lands in its one box.
    const XMVECTOR pivot = XMLoadFloat3(&over.pivotMeters);
    const XMVECTOR toMiddle = XMVectorSubtract(XMVectorAdd(runnerFeet, XMVectorSet(0.0f, 0.45f, 0.0f, 0.0f)), pivot);
    const float pitchRadians = std::atan2(XMVectorGetY(toMiddle), XMVectorGetZ(toMiddle));
    const float yawRadians = std::atan2(XMVectorGetX(toMiddle), XMVectorGetZ(toMiddle));
    const Game::ChaseView down = Game::PlaceChaseCamera(arena, FEET, yawRadians, pitchRadians);
    const Game::CrosshairAim aim = Game::AimThroughCrosshair(arena, down, FEET, others);
    Assert::IsTrue(aim.onSoldier);
    Assert::IsTrue(
      Game::RayBoxMeters(Game::ShotOriginAt(FEET), ShotDirection(down, aim), 150.0f, Game::BodyOf(Game::BodyKind::Runner, runnerFeet))
        .has_value());
  }

  TEST_METHOD(TheCrosshairFindsTheGroundTheCoverAndTheOpenSky)
  {
    const Game::Arena arena = LevelArena({{.min = {95.0f, 0.0f, 130.0f}, .max = {105.0f, 3.0f, 132.0f}}});
    const XMVECTOR from = Game::ShotOriginAt(FEET);

    const Game::ChaseView atCover = Game::PlaceChaseCamera(arena, FEET, 0.0f, 0.0f);
    const Game::CrosshairAim onCover = Game::AimThroughCrosshair(arena, atCover, FEET, {});
    Assert::IsFalse(onCover.onSoldier);
    Assert::AreEqual(130.0f, onCover.pointMeters.z, 1.0e-2f);

    const Game::ChaseView atGround = Game::PlaceChaseCamera(arena, FEET, 0.0f, -0.3f);
    const Game::CrosshairAim onGround = Game::AimThroughCrosshair(arena, atGround, FEET, {});
    Assert::AreEqual(0.0f, onGround.pointMeters.y, 0.05f);
    Assert::IsTrue(MissMeters(from, ShotDirection(atGround, onGround), onGround.pointMeters) < 0.02f);

    // Nothing there: the shot goes to a far point on the line, which is nearly the camera's own direction.
    const Game::ChaseView atSky = Game::PlaceChaseCamera(arena, FEET, 0.0f, 0.5f);
    const Game::CrosshairAim onSky = Game::AimThroughCrosshair(arena, atSky, FEET, {});
    Assert::AreEqual(Game::AIM_FAR_METERS, ApartMeters(onSky.pointMeters, atSky.pivotMeters), 1.0e-2f);
    Assert::IsTrue(std::abs(onSky.yawOffsetRadians) < 0.01f && std::abs(onSky.pitchOffsetRadians) < 0.01f);
  }

  TEST_METHOD(TheFallenAndWhatStandsBehindTheCameraAreNotAimedAt)
  {
    const Game::Arena arena = LevelArena();
    const Game::ChaseView view = Game::PlaceChaseCamera(arena, FEET, 0.0f, 0.0f);

    Game::SoldierView fallen = SoldierAt(ChestOnTheLine(view, 20.0f));
    fallen.platingPoints = 0.0f;
    // Between the camera and the player's own soldier, on the line through the crosshair.
    const std::vector<Game::SoldierView> others{fallen, SoldierAt(ChestOnTheLine(view, -1.5f))};
    Assert::IsFalse(Game::AimThroughCrosshair(arena, view, FEET, others).onSoldier);
    // The same soldier standing in front is aimed at, so it was being fallen that kept the first one out.
    Assert::IsTrue(
      Game::AimThroughCrosshair(arena, view, FEET, std::vector<Game::SoldierView>{SoldierAt(ChestOnTheLine(view, 20.0f))}).onSoldier);
  }

  TEST_METHOD(TheSoldierIsNotInFrontOfWhatIsAimedAt)
  {
    // The line through the crosshair passes over the player's own head and beside its body, with room to spare.
    const Game::Arena arena = LevelArena();
    for (const float pitchRadians : {-0.6f, -0.2f, 0.0f, 0.2f})
    {
      const Game::ChaseView view = Game::PlaceChaseCamera(arena, FEET, 0.4f, pitchRadians);
      const XMVECTOR eye = XMLoadFloat3(&view.eyeMeters);
      const XMVECTOR look = Game::AimOf(view.yawRadians, view.pitchRadians);
      Game::Box body = Game::BodyAt(FEET);
      Game::Box head = Game::HeadAt(FEET);
      // Grown by a hand's width for the arms and the rifle the boxes do not have.
      for (Game::Box* box : {&body, &head})
      {
        box->min = {box->min.x - 0.15f, box->min.y, box->min.z - 0.15f};
        box->max = {box->max.x + 0.15f, box->max.y + 0.1f, box->max.z + 0.15f};
      }
      Assert::IsFalse(Game::RayBoxMeters(eye, look, 20.0f, body).has_value());
      Assert::IsFalse(Game::RayBoxMeters(eye, look, 20.0f, head).has_value());
    }
  }

  TEST_METHOD(CoverBesideTheSoldierKeepsTheCameraOutOfIt)
  {
    // A tall wall half a meter to the soldier's right, where the pivot would otherwise be.
    const Game::Arena walled = LevelArena({{.min = {100.5f, 0.0f, 90.0f}, .max = {103.0f, 4.0f, 110.0f}}});
    const Game::ChaseView view = Game::PlaceChaseCamera(walled, FEET, 0.0f, 0.0f);
    Assert::AreEqual(100.5f - Game::CHASE_CLEARANCE_METERS, view.pivotMeters.x, 1.0e-3f);
    Assert::IsTrue(view.eyeMeters.x < 100.5f);
    // Over the other shoulder nothing is in the way.
    const Game::ChaseView left = Game::PlaceChaseCamera(walled, FEET, 0.0f, 0.0f, {.shoulderMeters = -0.7f});
    Assert::AreEqual(FEET_X_METERS - 0.7f, left.pivotMeters.x, 1.0e-3f);
  }

  TEST_METHOD(AShotThatCoverWillStopIsSaidToBeBlocked)
  {
    // A tall box straight ahead of the soldier that ends just short of the camera's line: the camera
    // sees past its edge to a soldier behind, and the weapon, which is at the chest, does not.
    const Game::Arena arena = LevelArena({{.min = {99.0f, 0.0f, 103.0f}, .max = {100.4f, 4.0f, 104.0f}}});
    const Game::ChaseView view = Game::PlaceChaseCamera(arena, FEET, 0.0f, 0.0f);
    const std::vector<Game::SoldierView> others{SoldierAt(ChestOnTheLine(view, 30.0f))};
    const Game::CrosshairAim aim = Game::AimThroughCrosshair(arena, view, FEET, others);
    Assert::IsTrue(aim.onSoldier);
    Assert::IsTrue(aim.shotBlocked);
    // In the open nothing is.
    Assert::IsFalse(Game::AimThroughCrosshair(LevelArena(), view, FEET, others).shotBlocked);
    // And a shot at the cover itself is not blocked by the cover it is aimed at.
    const Game::Arena wall = LevelArena({{.min = {95.0f, 0.0f, 130.0f}, .max = {105.0f, 3.0f, 132.0f}}});
    Assert::IsFalse(Game::AimThroughCrosshair(wall, view, FEET, {}).shotBlocked);
  }

  TEST_METHOD(TheRigIsMovedByHandAndKeptWithinReason)
  {
    const Game::ChaseRig rig;
    const Game::ChaseRig moved = Game::Adjusted(rig, 1.0f, -1.0f, 1.0f, 0.25f);
    Assert::AreEqual(rig.pivotHeightMeters + 0.25f, moved.pivotHeightMeters, 1.0e-5f);
    Assert::AreEqual(rig.shoulderMeters - 0.25f, moved.shoulderMeters, 1.0e-5f);
    Assert::AreEqual(rig.distanceMeters + 0.25f, moved.distanceMeters, 1.0e-5f);

    const Game::ChaseRig far = Game::Adjusted(rig, 1.0f, -1.0f, 1.0f, 60.0f);
    Assert::AreEqual(Game::CHASE_HIGHEST_PIVOT_METERS, far.pivotHeightMeters, 0.0f);
    Assert::AreEqual(-Game::CHASE_WIDEST_SHOULDER_METERS, far.shoulderMeters, 0.0f);
    Assert::AreEqual(Game::CHASE_LONGEST_DISTANCE_METERS, far.distanceMeters, 0.0f);

    // The camera goes where the rig says.
    const Game::ChaseView view = Game::PlaceChaseCamera(LevelArena(), FEET, 0.0f, 0.0f, moved);
    Assert::AreEqual(FEET_X_METERS + moved.shoulderMeters, view.eyeMeters.x, 1.0e-4f);
    Assert::AreEqual(moved.pivotHeightMeters, view.eyeMeters.y, 1.0e-4f);
    Assert::AreEqual(FEET_Z_METERS - moved.distanceMeters, view.eyeMeters.z, 1.0e-4f);
  }

  TEST_METHOD(AKickedCameraGoesStraightBackFromTheCrosshair)
  {
    const Game::ChaseView view{.eyeMeters = {3.0f, 4.0f, 5.0f}, .yawRadians = 0.7f, .pitchRadians = -0.2f};
    const XMVECTOR moved = XMVectorSubtract(Game::KickedEye(view, 0.06f), XMLoadFloat3(&view.eyeMeters));
    Assert::AreEqual(-0.06f, XMVectorGetX(XMVector3Dot(moved, Game::AimOf(view.yawRadians, view.pitchRadians))), 1.0e-5f);
    Assert::AreEqual(0.06f, XMVectorGetX(XMVector3Length(moved)), 1.0e-5f);
    Assert::IsTrue(Game::MOST_CAMERA_KICK_METERS < Game::CHASE_CLEARANCE_METERS);
  }
};

} // namespace GameAppTests
