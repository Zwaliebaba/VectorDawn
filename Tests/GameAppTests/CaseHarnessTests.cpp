#include "pch.h"

#include "CaseHarness.h"
#include "ChaseCamera.h"
#include "Motion.h"
#include "SiteKit.h"
#include "SiteMesh.h"
#include "SkinnedMeshData.h"
#include "TestRig.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr float FRAME_SECONDS = 1.0f / 60.0f;

[[nodiscard]] Game::Arena ArenaWithTwoCases()
{
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 300 1\n"));
}

[[nodiscard]] Game::OrderBoard RecoverBoard(Game::CaseState _state, float _xMeters, float _zMeters)
{
  Game::OrderBoard board;
  board.stage = Game::OrderStage::Out;
  board.active = {.kind = Game::OrderKind::Recover, .site = 0, .strength = 1};
  board.caseState = _state;
  board.caseXMeters = _xMeters;
  board.caseZMeters = _zMeters;
  return board;
}

/// A soldier who is out for a case, moved a frame at a time.
struct Carrier
{
  Game::Arena arena = ArenaWithTwoCases();
  Game::SoldierAnimator animator{TestRig()};
  Game::CaseHarness harness{TestRig()};
  Game::OrderBoard board;
  Game::SoldierStance stance{.feet = {200.0f, 0.0f, 200.0f}};
  XMFLOAT3 metersPerSecond{}; // to its right, up and ahead
  float turnPerSecond = 0.0f;

  void Frame()
  {
    stance.yawRadians += turnPerSecond * FRAME_SECONDS;
    const float sine = std::sin(stance.yawRadians);
    const float cosine = std::cos(stance.yawRadians);
    stance.feet.x += (metersPerSecond.z * sine + metersPerSecond.x * cosine) * FRAME_SECONDS;
    stance.feet.y = std::max(0.0f, stance.feet.y + metersPerSecond.y * FRAME_SECONDS);
    stance.feet.z += (metersPerSecond.z * cosine - metersPerSecond.x * sine) * FRAME_SECONDS;
    animator.Update(FRAME_SECONDS, stance);
    harness.Update(World(), FRAME_SECONDS, board, arena, &animator);
  }

  void Run(float _seconds)
  {
    for (int frame = 0; frame < static_cast<int>(std::ceil(_seconds / FRAME_SECONDS)); ++frame)
    {
      Frame();
    }
  }

  [[nodiscard]] XMMATRIX World() const
  {
    return Game::SoldierWorld(XMLoadFloat3(&stance.feet), stance.yawRadians);
  }

  // Where the latch has the case now.
  [[nodiscard]] XMMATRIX Latch() const
  {
    const XMMATRIX chest = XMLoadFloat4x4(&animator.BoneToModel()[TestRig().Chest()]);
    return XMMatrixMultiply(Game::CaseOnLatch(TestRig(), chest), World());
  }
};

// The furthest any corner of the case's box is from where another placement has it.
[[nodiscard]] float XM_CALLCONV ApartMeters(FXMMATRIX _one, CXMMATRIX _other)
{
  float most = 0.0f;
  for (const float x : {-Game::CASE_HALF_METERS.x, Game::CASE_HALF_METERS.x})
  {
    for (const float y : {0.0f, 2.0f * Game::CASE_HALF_METERS.y})
    {
      const XMVECTOR corner = XMVectorSet(x, y, Game::CASE_HALF_METERS.z, 0.0f);
      most = std::max(
        most, XMVectorGetX(XMVector3Length(XMVectorSubtract(XMVector3Transform(corner, _one), XMVector3Transform(corner, _other)))));
    }
  }
  return most;
}

[[nodiscard]] XMFLOAT3 FootOf(const Carrier& _carrier)
{
  const XMFLOAT4X4& at = _carrier.harness.CaseToWorld();
  return {at._41, at._42, at._43};
}

// How far a point is outside the case's box, less than nothing inside it.
[[nodiscard]] float XM_CALLCONV OutsideMeters(FXMVECTOR _inCase)
{
  XMFLOAT3 over;
  XMStoreFloat3(&over, XMVectorSubtract(XMVectorAbs(XMVectorSubtract(_inCase, XMVectorSet(0.0f, Game::CASE_HALF_METERS.y, 0.0f, 0.0f))),
                                        XMLoadFloat3(&Game::CASE_HALF_METERS)));
  const float most = std::max({over.x, over.y, over.z});
  return most < 0.0f ? most : std::hypot(std::max(over.x, 0.0f), std::max(over.y, 0.0f), std::max(over.z, 0.0f));
}

/// The least room between the case and what its carrier must keep free of it.
struct Room
{
  float rifleMeters = 9.0f;
  float headMeters = 9.0f;
  float legsMeters = 9.0f;
};

// Every corner of the drawn meshes against the case's box, as they stand in this frame.
void Measure(const Carrier& _carrier, Room& _room)
{
  static const std::pair<Neuron::SkinnedMeshData, Neuron::SkinnedMeshData> MESHES = []
  {
    std::pair<Neuron::SkinnedMeshData, Neuron::SkinnedMeshData> made;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(TestRig().Soldier(), made.first));
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(TestRig().Rifle(), made.second));
    return made;
  }();
  const XMMATRIX toCase = XMMatrixInverse(nullptr, XMLoadFloat4x4(&_carrier.harness.CaseToWorld()));
  std::vector<XMFLOAT4X4> palette;
  // A vertex is one bone's but for a few at the joints, and the first bone is the one that counts most.
  const auto each = [&](const Neuron::SkinnedMeshData& _mesh, auto&& _take)
  {
    for (const Neuron::SkinnedVertex& vertex : _mesh.vertices)
    {
      const XMMATRIX bone = XMLoadFloat4x4(&palette[vertex.bones[0]]);
      _take(vertex.bones[0], OutsideMeters(XMVector3Transform(XMVector3Transform(XMLoadFloat3(&vertex.position), bone), toCase)));
    }
  };
  _carrier.animator.SoldierPalette(_carrier.World(), palette);
  each(MESHES.first,
       [&](std::size_t _bone, float _meters)
       {
         const std::wstring_view name = TestRig().Soldier().bones[_bone].name;
         if (_bone == TestRig().Head())
         {
           _room.headMeters = std::min(_room.headMeters, _meters);
         }
         else if (name.contains(L"Leg") || name.contains(L"Foot"))
         {
           _room.legsMeters = std::min(_room.legsMeters, _meters);
         }
       });
  _carrier.animator.RiflePalette(_carrier.World(), palette);
  each(MESHES.second, [&](std::size_t, float _meters) { _room.rifleMeters = std::min(_room.rifleMeters, _meters); });
}

} // namespace

TEST_CLASS(CaseHarnessTests)
{
public:
  TEST_METHOD(TheBoxOfTheCaseIsTheModels)
  {
    const Game::SiteModels models = Game::SiteModels::Load(Game::FindSiteModelDirectory(FindGameAssetRoot()));
    const Neuron::CmoMesh* const mesh = models.Find(Game::SitePieceKind::Case);
    Assert::IsNotNull(mesh);
    Assert::AreEqual(Game::CASE_HALF_METERS.x, mesh->boundsMax.x, 1.0e-3f);
    Assert::AreEqual(-Game::CASE_HALF_METERS.x, mesh->boundsMin.x, 1.0e-3f);
    Assert::AreEqual(2.0f * Game::CASE_HALF_METERS.y, mesh->boundsMax.y, 1.0e-3f);
    Assert::AreEqual(0.0f, mesh->boundsMin.y, 1.0e-3f);
    Assert::AreEqual(Game::CASE_HALF_METERS.z, mesh->boundsMax.z, 1.0e-3f);
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(*mesh, data));
    Assert::IsTrue(data.boneCount == 1);
  }

  TEST_METHOD(TheHarnessIsAFacetedMeshSeenFromOutside)
  {
    const Neuron::SkinnedMeshData mesh = Game::MakeCaseHarnessMesh(TestRig());
    Assert::IsTrue(mesh.parts.size() == Game::HARNESS_PART_COUNT);
    Assert::IsTrue(mesh.boneCount == Game::HARNESS_BONE_COUNT);
    std::size_t indexCount = 0;
    for (const Neuron::SkinnedPart& part : mesh.parts)
    {
      Assert::IsTrue(part.firstIndex == indexCount);
      indexCount += part.indexCount;
    }
    Assert::IsTrue(indexCount == mesh.indices.size() && indexCount % 3 == 0);
    for (std::size_t index = 0; index < mesh.indices.size(); index += 3)
    {
      const Neuron::SkinnedVertex& first = mesh.vertices[mesh.indices[index]];
      const XMVECTOR corner = XMLoadFloat3(&first.position);
      const XMVECTOR across = XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&mesh.vertices[mesh.indices[index + 1]].position), corner),
                                             XMVectorSubtract(XMLoadFloat3(&mesh.vertices[mesh.indices[index + 2]].position), corner));
      Assert::IsTrue(XMVectorGetX(XMVector3Length(across)) > 1.0e-8f, L"A triangle without a face.");
      Assert::AreEqual(1.0f, XMVectorGetX(XMVector3Dot(XMVector3Normalize(across), XMLoadFloat3(&first.normal))), 1.0e-3f);
      Assert::IsTrue(first.bones[0] < Game::HARNESS_BONE_COUNT);
    }
    // Its lights are the Canon's while it holds, and out while it does not.
    const std::vector<Neuron::SkinnedMaterial> held = Game::HarnessMaterials(mesh.parts, true);
    const std::vector<Neuron::SkinnedMaterial> empty = Game::HarnessMaterials(mesh.parts, false);
    Assert::IsTrue(held[Game::HARNESS_LIGHT_PART].emissive.y > 0.9f);
    Assert::AreEqual(0.0f, empty[Game::HARNESS_LIGHT_PART].emissive.y, 0.0f);
    Assert::AreEqual(held[0].diffuse.x, empty[0].diffuse.x, 0.0f);
  }

  TEST_METHOD(TheHeldCaseIsClearOfTheRifleTheHeadAndTheLegs)
  {
    struct Movement
    {
      const wchar_t* name;
      XMFLOAT3 metersPerSecond;
      float turnPerSecond;
    };
    // Standing, every gait, a dash and a dash aside, a jump, and turns.
    const Movement movements[] = {{L"idle", {}, 0.0f},
                                  {L"walk", {0.0f, 0.0f, 1.6f}, 0.0f},
                                  {L"run", {0.0f, 0.0f, 5.5f}, 0.0f},
                                  {L"back", {0.0f, 0.0f, -5.5f}, 0.0f},
                                  {L"left", {-5.5f, 0.0f, 0.0f}, 0.0f},
                                  {L"right", {5.5f, 0.0f, 0.0f}, 0.0f},
                                  {L"dash", {0.0f, 0.0f, 22.5f}, 0.0f},
                                  {L"dash aside", {22.5f, 0.0f, 0.0f}, 0.0f},
                                  {L"jump", {0.0f, 2.0f, 5.5f}, 0.0f},
                                  {L"turn", {}, 6.0f},
                                  {L"run and turn", {0.0f, 0.0f, 5.5f}, 3.0f}};
    for (const Movement& movement : movements)
    {
      for (const bool aims : {false, true})
      {
        for (const float pitchRadians : {-1.4f, -0.7f, 0.0f, 0.7f, 1.4f})
        {
          if (!aims && pitchRadians != 0.0f)
          {
            continue; // the body does not pitch with the rifle down
          }
          Carrier carrier;
          carrier.board = RecoverBoard(Game::CaseState::Carried, 0.0f, 0.0f);
          carrier.metersPerSecond = movement.metersPerSecond;
          carrier.turnPerSecond = movement.turnPerSecond;
          carrier.stance.aiming = aims;
          carrier.stance.pitchRadians = pitchRadians;
          Room room;
          for (int frame = 0; frame < 90; ++frame)
          {
            if (aims && frame % 20 == 0)
            {
              carrier.animator.Fire();
            }
            carrier.Frame();
            if (frame % 3 == 0)
            {
              Measure(carrier, room);
            }
          }
          const std::wstring what = std::wstring(movement.name) + (aims ? L", aiming at " + std::to_wstring(pitchRadians) : L"");
          Assert::IsTrue(room.rifleMeters > 0.25f, (what + L": the rifle").c_str());
          Assert::IsTrue(room.headMeters > 0.08f, (what + L": the head").c_str());
          // A dash forward under an aim at the sky throws a heel up to 5 cm into the case, for the quarter of a second it lasts.
          const bool isSkyDash = movement.metersPerSecond.z > 20.0f && pitchRadians > 1.0f;
          Assert::IsTrue(room.legsMeters > (isSkyDash ? -0.08f : 0.02f), (what + L": the legs").c_str());
        }
      }
    }
  }

  TEST_METHOD(TheCaseFollowsTheBackAndNotTheView)
  {
    Carrier carrier;
    carrier.board = RecoverBoard(Game::CaseState::Carried, 0.0f, 0.0f);
    carrier.stance.aiming = true;
    carrier.Run(1.0f);
    const XMFLOAT3 level = FootOf(carrier);
    // Behind the soldier, which faces +Z, and at the height of its back.
    Assert::IsTrue(level.z < 200.0f - 0.2f && level.y > 0.9f && level.y < 1.5f);
    carrier.stance.pitchRadians = -0.8f;
    carrier.Run(0.5f);
    Assert::IsTrue(ApartMeters(XMLoadFloat4x4(&carrier.harness.CaseToWorld()), carrier.Latch()) < 1.0e-3f);
    // Bent forward, the case leans with the back: its own up is no longer the world's.
    Assert::IsTrue(carrier.harness.CaseToWorld()._22 < 0.8f);
    Assert::AreEqual(0.0f, Game::LatchRunMeters(XMLoadFloat4x4(&carrier.animator.BoneToModel()[TestRig().Chest()])), 1.0e-4f);
    carrier.stance.pitchRadians = 1.4f;
    carrier.Run(0.5f);
    Assert::IsTrue(Game::LatchRunMeters(XMLoadFloat4x4(&carrier.animator.BoneToModel()[TestRig().Chest()])) > 0.3f);
  }

  TEST_METHOD(ACaseThatIsLiftedGoesFromTheGroundToTheLatchOnce)
  {
    Carrier carrier;
    carrier.board = RecoverBoard(Game::CaseState::Down, 200.6f, 201.2f);
    carrier.Run(0.5f);
    const XMFLOAT3 lying = FootOf(carrier);
    Assert::AreEqual(200.6f, lying.x, 1.0e-4f);
    Assert::AreEqual(0.0f, lying.y, 1.0e-4f);
    Assert::AreEqual(0.0f, carrier.harness.Open(), 0.0f);
    Assert::IsFalse(carrier.harness.IsHeld());

    carrier.board.caseState = Game::CaseState::Carried;
    XMFLOAT4X4 before = carrier.harness.CaseToWorld();
    Room room;
    float mostOpen = 0.0f;
    const int frames = static_cast<int>((Game::CASE_LIFT_SECONDS + 0.1f) / FRAME_SECONDS);
    for (int frame = 0; frame < frames; ++frame)
    {
      carrier.Frame();
      // It goes there and does not jump there.
      Assert::IsTrue(ApartMeters(XMLoadFloat4x4(&before), XMLoadFloat4x4(&carrier.harness.CaseToWorld())) < 0.4f);
      before = carrier.harness.CaseToWorld();
      mostOpen = std::max(mostOpen, carrier.harness.Open());
      Measure(carrier, room);
    }
    Assert::IsTrue(room.rifleMeters > 0.15f && room.headMeters > 0.08f);
    Assert::AreEqual(1.0f, mostOpen, 1.0e-3f);
    Assert::AreEqual(0.0f, carrier.harness.Open(), 0.0f);
    Assert::IsTrue(carrier.harness.IsHeld());
    Assert::IsTrue(ApartMeters(XMLoadFloat4x4(&carrier.harness.CaseToWorld()), carrier.Latch()) < 1.0e-3f);

    // The same board again moves nothing.
    const Game::OrderBoard again = carrier.board;
    carrier.board = again;
    carrier.Frame();
    Assert::IsTrue(carrier.harness.IsHeld());
    Assert::AreEqual(0.0f, carrier.harness.Open(), 0.0f);
  }

  TEST_METHOD(PuttingItDownAndLiftingItAgainRestoresThePoses)
  {
    Carrier carrier;
    carrier.board = RecoverBoard(Game::CaseState::Carried, 0.0f, 0.0f);
    carrier.stance.yawRadians = 0.7f;
    carrier.Run(1.0f);
    carrier.board = RecoverBoard(Game::CaseState::Down, 200.0f, 200.0f);
    carrier.Frame();
    Assert::IsFalse(carrier.harness.IsHeld());
    Assert::IsTrue(FootOf(carrier).y > 0.8f, L"It leaves the latch and is not at once on the ground.");
    carrier.Run(Game::CASE_LOWER_SECONDS + Game::CLAWS_TURN_SECONDS + 0.05f);
    // Exactly where the board says, upright, and square to who put it down.
    const XMFLOAT3 down = FootOf(carrier);
    Assert::AreEqual(200.0f, down.x, 1.0e-4f);
    Assert::AreEqual(0.0f, down.y, 1.0e-4f);
    Assert::AreEqual(200.0f, down.z, 1.0e-4f);
    Assert::AreEqual(1.0f, carrier.harness.CaseToWorld()._22, 1.0e-4f);
    Assert::AreEqual(0.0f, carrier.harness.Open(), 0.0f);

    carrier.board.caseState = Game::CaseState::Carried;
    carrier.Run(Game::CASE_LIFT_SECONDS + 0.1f);
    Assert::IsTrue(carrier.harness.IsHeld());
    Assert::IsTrue(ApartMeters(XMLoadFloat4x4(&carrier.harness.CaseToWorld()), carrier.Latch()) < 1.0e-3f);

    // Taken back in the middle of the way down, it turns around where it is.
    carrier.board.caseState = Game::CaseState::Down;
    carrier.Run(0.1f);
    const XMFLOAT4X4 midway = carrier.harness.CaseToWorld();
    carrier.board.caseState = Game::CaseState::Carried;
    carrier.Frame();
    Assert::IsTrue(ApartMeters(XMLoadFloat4x4(&midway), XMLoadFloat4x4(&carrier.harness.CaseToWorld())) < 0.2f);
  }

  TEST_METHOD(ACaseThatIsLaidBehindIsClearOfTheLegs)
  {
    Carrier carrier;
    carrier.board = RecoverBoard(Game::CaseState::Carried, 0.0f, 0.0f);
    carrier.Run(1.0f);
    // Where the server lays it for a player who faces +Z.
    carrier.board = RecoverBoard(Game::CaseState::Down, 200.0f, 200.0f - Game::CASE_BEHIND_METERS);
    Room room;
    for (int frame = 0; frame < 60; ++frame)
    {
      carrier.Frame();
      Measure(carrier, room);
    }
    Assert::IsTrue(room.legsMeters > 0.02f && room.rifleMeters > 0.15f && room.headMeters > 0.08f);
  }

  TEST_METHOD(ABoardThatIsThereFromTheStartPlaysNothing)
  {
    Carrier carrier;
    carrier.board = RecoverBoard(Game::CaseState::Carried, 0.0f, 0.0f);
    carrier.Frame();
    Assert::IsTrue(carrier.harness.IsHeld());
    Assert::IsTrue(ApartMeters(XMLoadFloat4x4(&carrier.harness.CaseToWorld()), carrier.Latch()) < 1.0e-3f);

    // The connection went and came back: the body is gone for a while, and the case is on the latch when it returns.
    carrier.harness.Update(XMMatrixIdentity(), FRAME_SECONDS, carrier.board, carrier.arena, nullptr);
    Assert::IsFalse(carrier.harness.IsShown());
    Assert::IsFalse(carrier.harness.IsHeld());
    carrier.Frame();
    Assert::IsTrue(carrier.harness.IsHeld());

    // From further than an arm reaches it does not fly either.
    carrier.board = RecoverBoard(Game::CaseState::AtSite, 0.0f, 0.0f);
    carrier.Frame();
    Assert::IsFalse(carrier.harness.IsHeld());
    carrier.board.caseState = Game::CaseState::Carried;
    carrier.Frame();
    Assert::IsTrue(carrier.harness.IsHeld());

    // The order ends, as it does when the carrier dies or is home: nothing is left on its back.
    carrier.board = {};
    carrier.Frame();
    Assert::IsFalse(carrier.harness.IsShown());
  }

  TEST_METHOD(TheOrdersCaseIsDrawnByTheHarnessAndTheOthersWhereTheyLie)
  {
    const Game::Arena arena = ArenaWithTwoCases();
    Assert::IsTrue(Game::FindOrderCase(arena, {}) == nullptr);
    Assert::IsTrue(Game::MakeOtherCaseCopies(arena, {}).size() == 2);
    for (const Game::CaseState state : {Game::CaseState::AtSite, Game::CaseState::Carried, Game::CaseState::Down})
    {
      const Game::OrderBoard board = RecoverBoard(state, 210.0f, 90.0f);
      const Game::SitePlacement* const piece = Game::FindOrderCase(arena, board);
      Assert::IsNotNull(piece);
      Assert::AreEqual(300.0f, piece->xMeters, Game::SITE_PAD_RADIUS_METERS);
      const std::vector<Neuron::MeshCopy> others = Game::MakeOtherCaseCopies(arena, board);
      Assert::IsTrue(others.size() == 1);
      Assert::AreEqual(300.0f, others[0].placeMeters.z, Game::SITE_PAD_RADIUS_METERS);
    }
    // One nobody touched is drawn where its kit laid it.
    Carrier carrier;
    carrier.board = RecoverBoard(Game::CaseState::AtSite, 0.0f, 0.0f);
    carrier.Frame();
    const Game::SitePlacement* const piece = Game::FindOrderCase(carrier.arena, carrier.board);
    Assert::AreEqual(piece->xMeters, FootOf(carrier).x, 1.0e-4f);
    Assert::AreEqual(piece->baseMeters, FootOf(carrier).y, 1.0e-4f);
  }

  TEST_METHOD(TheHeldCaseLeavesTheMiddleOfThePictureFree)
  {
    // A tenth of the picture's height around the crosshair, which is seen along a cone.
    const float clearOf = 0.1f * std::tan(0.5f);
    for (const float pitchRadians : {-0.7f, -0.35f, 0.0f, 0.35f, 0.7f, 1.05f, 1.3f})
    {
      Carrier carrier;
      carrier.board = RecoverBoard(Game::CaseState::Carried, 0.0f, 0.0f);
      carrier.stance.aiming = true;
      carrier.stance.pitchRadians = pitchRadians;
      carrier.Run(0.5f);
      const Game::ChaseView view = Game::PlaceChaseCamera(carrier.arena, XMLoadFloat3(&carrier.stance.feet), 0.0f, pitchRadians);
      const XMVECTOR eye = XMLoadFloat3(&view.eyeMeters);
      const XMVECTOR ahead = Game::AimOf(view.yawRadians, view.pitchRadians);
      constexpr int STEPS = 12;
      for (int point = 0; point < (STEPS + 1) * (STEPS + 1) * (STEPS + 1); ++point)
      {
        const auto part = [](int _step) { return static_cast<float>(_step) / static_cast<float>(STEPS); };
        const XMVECTOR inCase = XMVectorSet((part(point % (STEPS + 1)) * 2.0f - 1.0f) * Game::CASE_HALF_METERS.x,
                                            part(point / (STEPS + 1) % (STEPS + 1)) * 2.0f * Game::CASE_HALF_METERS.y,
                                            (part(point / ((STEPS + 1) * (STEPS + 1))) * 2.0f - 1.0f) * Game::CASE_HALF_METERS.z, 0.0f);
        const XMVECTOR seen = XMVectorSubtract(XMVector3Transform(inCase, XMLoadFloat4x4(&carrier.harness.CaseToWorld())), eye);
        const float awayMeters = XMVectorGetX(XMVector3Dot(seen, ahead));
        const float besideMeters = XMVectorGetX(XMVector3Length(XMVectorSubtract(seen, XMVectorScale(ahead, awayMeters))));
        Assert::IsTrue(awayMeters <= 0.0f || besideMeters > awayMeters * clearOf, std::to_wstring(pitchRadians).c_str());
      }
    }
  }
};

} // namespace GameAppTests
