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

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr float FEET_X_METERS = 100.0f;
constexpr float FEET_Z_METERS = 100.0f;
const DirectX::XMVECTORF32 FEET = {{{FEET_X_METERS, 0.0f, FEET_Z_METERS, 0.0f}}};

Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), std::move(_cover)};
}

Game::SoldierView XM_CALLCONV SoldierAt(DirectX::FXMVECTOR _feet)
{
  Game::SoldierView soldier;
  soldier.id = 2;
  DirectX::XMStoreFloat3(&soldier.feet, _feet);
  soldier.platingPoints = 110.0f;
  return soldier;
}

// The way a shot leaves, as the server works it out from the facing and the aim's offsets.
DirectX::XMVECTOR XM_CALLCONV ShotDirection(const Game::ChaseView& _view, const Game::CrosshairAim& _aim)
{
  return Game::AimOf(_view.yawRadians + _aim.yawOffsetRadians, _view.pitchRadians + _aim.pitchOffsetRadians);
}

// How far a line passes from a point.
float XM_CALLCONV MissMeters(DirectX::FXMVECTOR _from, DirectX::FXMVECTOR _direction, const DirectX::XMFLOAT3& _point)
{
  return DirectX::XMVectorGetX(
    DirectX::XMVector3LinePointDistance(_from, DirectX::XMVectorAdd(_from, _direction), DirectX::XMLoadFloat3(&_point)));
}

// How far apart two stored points are.
float ApartMeters(const DirectX::XMFLOAT3& _a, const DirectX::XMFLOAT3& _b)
{
  return DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&_a), DirectX::XMLoadFloat3(&_b))));
}

// The point on the ground under the one `_meters` along the crosshair's line.
DirectX::XMVECTOR XM_CALLCONV GroundAlong(const Game::ChaseView& _view, float _meters)
{
  const DirectX::XMVECTOR look = Game::AimOf(_view.yawRadians, _view.pitchRadians);
  return DirectX::XMVectorSetY(DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&_view.pivotMeters), DirectX::XMVectorScale(look, _meters)),
                               0.0f);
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
    const Game::ChaseView pressed = Game::PlaceChaseCamera(walled, DirectX::XMVectorSet(100.0f, 0.0f, 99.4f, 0.0f), 0.0f, 0.0f);
    Assert::AreEqual(Game::CHASE_NEAREST_METERS, ApartMeters(pressed.eyeMeters, pressed.pivotMeters), 1.0e-3f);
  }

  TEST_METHOD(AShotGoesToWhatIsUnderTheCrosshair)
  {
    const Game::Arena arena = LevelArena();
    // At every range a soldier stands exactly under the crosshair, which is half a meter aside of where the player's own soldier faces.
    for (const float rangeMeters : {4.0f, 10.0f, 25.0f, 60.0f, 110.0f})
    {
      const Game::ChaseView view = Game::PlaceChaseCamera(arena, FEET, 0.3f, 0.0f);
      const DirectX::XMVECTOR look = Game::AimOf(view.yawRadians, view.pitchRadians);
      const DirectX::XMVECTOR targetFeet = GroundAlong(view, rangeMeters);
      const std::vector<Game::SoldierView> others{SoldierAt(targetFeet)};

      const Game::CrosshairAim aim = Game::AimThroughCrosshair(arena, view, FEET, others);
      Assert::IsTrue(aim.onSoldier);
      const DirectX::XMVECTOR from = Game::ShotOriginAt(FEET);
      // The shot as the server will fire it lands in the soldier, and where the player was looking.
      const bool lands = Game::RayBoxMeters(from, ShotDirection(view, aim), 150.0f, Game::BodyAt(targetFeet)).has_value() ||
                         Game::RayBoxMeters(from, ShotDirection(view, aim), 150.0f, Game::HeadAt(targetFeet)).has_value();
      Assert::IsTrue(lands);
      Assert::IsTrue(MissMeters(from, ShotDirection(view, aim), aim.pointMeters) < 0.02f);
      // Along the camera's own direction it would have passed the soldier by.
      Assert::IsFalse(Game::RayBoxMeters(from, look, 150.0f, Game::BodyAt(targetFeet)).has_value());
    }
  }

  TEST_METHOD(TheCrosshairFindsTheGroundTheCoverAndTheOpenSky)
  {
    const Game::Arena arena = LevelArena({{.min = {95.0f, 0.0f, 130.0f}, .max = {105.0f, 3.0f, 132.0f}}});
    const DirectX::XMVECTOR from = Game::ShotOriginAt(FEET);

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

    Game::SoldierView fallen = SoldierAt(GroundAlong(view, 20.0f));
    fallen.platingPoints = 0.0f;
    // Between the camera and the player's own soldier, on the line through the crosshair.
    const std::vector<Game::SoldierView> others{fallen, SoldierAt(GroundAlong(view, -1.5f))};
    Assert::IsFalse(Game::AimThroughCrosshair(arena, view, FEET, others).onSoldier);
  }
};

} // namespace GameAppTests
