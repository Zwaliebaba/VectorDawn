#include "pch.h"

#include "BonePose.h"
#include "SkinnedMeshData.h"
#include "SoldierRig.h"
#include "TestRig.h"

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

// The meshes as the files hold them, before the rig mirrors them.
[[nodiscard]] Neuron::CmoMesh LoadRaw(const wchar_t* _file)
{
  const std::filesystem::path directory = Game::FindSoldierModelDirectory(FindGameAssetRoot());
  Neuron::CmoModel model;
  Assert::IsTrue(Neuron::LoadCmo(directory / _file, model) == Neuron::CmoFault::None);
  Assert::IsTrue(model.meshes.size() == 1);
  return std::move(model.meshes.front());
}

// The game's rifle as one rigid piece, without its skeleton.
[[nodiscard]] Neuron::CmoMesh RigidRifle()
{
  Neuron::CmoMesh rifle = LoadRaw(L"rifle_animated.cmo");
  rifle.skinning.clear();
  rifle.bones.clear();
  rifle.boneOrder.clear();
  rifle.clips.clear();
  return rifle;
}

[[nodiscard]] XMFLOAT3 BonePosition(const Neuron::CmoMesh& _mesh, const wchar_t* _bone)
{
  Neuron::BonePose pose;
  std::vector<XMFLOAT4X4> boneToModel;
  Neuron::BindPose(_mesh, pose);
  Neuron::ComputeBoneMatrices(_mesh, pose, boneToModel);
  const std::int32_t bone = Neuron::FindBone(_mesh, _bone);
  Assert::IsTrue(bone >= 0);
  const XMFLOAT4X4& matrix = boneToModel[static_cast<std::size_t>(bone)];
  return {matrix._41, matrix._42, matrix._43}; // where a bone is in the model is the fourth row of its matrix
}

} // namespace

TEST_CLASS(SoldierRigTests)
{
public:
  TEST_METHOD(TheModelsAreWhatTheDesignSaysTheyAre)
  {
    // Design/Art/Model/README.md: 20 bones and 16 clips, six materials; a rifle of two bones and four materials.
    // The game plays 14 of the clips, and not yet RunBackward and Jump.
    const Game::SoldierRig& rig = TestRig();
    Assert::IsTrue(rig.Soldier().bones.size() == 20);
    Assert::IsTrue(rig.Soldier().clips.size() == 16);
    Assert::IsTrue(rig.Soldier().materials.size() == 6);
    Assert::IsTrue(rig.Soldier().vertexBuffers.size() == 1 && rig.Soldier().vertexBuffers[0].size() == 8944);
    Assert::IsTrue(rig.Rifle().bones.size() == 2);
    Assert::IsTrue(rig.Rifle().materials.size() == 4);
    Assert::IsNotNull(rig.RifleReload());
  }

  TEST_METHOD(EveryClipIsTheOneItsNameSays)
  {
    const Game::SoldierRig& rig = TestRig();
    Assert::IsTrue(rig.Clip(Game::SoldierClip::Idle).name == L"Idle");
    Assert::IsTrue(rig.Clip(Game::SoldierClip::Sprint).name == L"Sprint");
    Assert::IsTrue(rig.Clip(Game::SoldierClip::HitReaction).name == L"HitReaction");
    Assert::IsTrue(rig.Clip(Game::SoldierClip::DeathForward).name == L"DeathForward");
    // The lengths the design gives, which the animation's timing leans on.
    Assert::AreEqual(0.5f, rig.Clip(Game::SoldierClip::Run).endSeconds - rig.Clip(Game::SoldierClip::Run).startSeconds, 1.0e-4f);
    Assert::AreEqual(0.1f, rig.Clip(Game::SoldierClip::Shoot).endSeconds - rig.Clip(Game::SoldierClip::Shoot).startSeconds, 1.0e-4f);
    Assert::AreEqual(0.1f, rig.Clip(Game::SoldierClip::HitReaction).endSeconds, 1.0e-4f);
  }

  TEST_METHOD(TheSoldierIsMirroredIntoTheLeftHandedWorld)
  {
    // ADR-007. In the file the soldier's left is +X. In the world +X is its right, it still faces +Z,
    // and it still stands on the ground.
    const Game::SoldierRig& rig = TestRig();
    Assert::IsTrue(BonePosition(rig.Soldier(), L"R_Hand").x > 0.2f);
    Assert::IsTrue(BonePosition(rig.Soldier(), L"L_Hand").x < -0.2f);
    Assert::AreEqual(-BonePosition(LoadRaw(L"soldier.cmo"), L"R_Hand").x, BonePosition(rig.Soldier(), L"R_Hand").x, 1.0e-6f);
    Assert::AreEqual(0.95f, BonePosition(rig.Soldier(), L"Hips").y, 1.0e-4f);

    // The rifle's barrel runs along +Z from the grip, in the file and in the world.
    Assert::IsTrue(rig.Rifle().boundsMax.z > 0.5f);
  }

  TEST_METHOD(EveryTriangleFacesTheWayItsNormalsSay)
  {
    // The mirror turns every triangle inside out and the rig turns it back. A mesh left inside out would
    // be culled from the front and drawn from behind.
    for (const Neuron::CmoMesh* mesh : {&TestRig().Soldier(), &TestRig().Rifle()})
    {
      Neuron::SkinnedMeshData data;
      Assert::IsTrue(Neuron::MakeSkinnedMeshData(*mesh, data));
      Assert::IsTrue(data.indices.size() % 3 == 0 && !data.indices.empty());
      std::size_t inward = 0;
      for (std::size_t first = 0; first + 2 < data.indices.size(); first += 3)
      {
        const Neuron::SkinnedVertex& a = data.vertices[data.indices[first]];
        const Neuron::SkinnedVertex& b = data.vertices[data.indices[first + 1]];
        const Neuron::SkinnedVertex& c = data.vertices[data.indices[first + 2]];
        // Clockwise seen from the front, in a left-handed world: the same rule the arena's meshes are held to.
        const XMVECTOR corner = XMLoadFloat3(&a.position);
        const XMVECTOR facing =
          XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&b.position), corner), XMVectorSubtract(XMLoadFloat3(&c.position), corner));
        const XMVECTOR normals = XMVectorAdd(XMVectorAdd(XMLoadFloat3(&a.normal), XMLoadFloat3(&b.normal)), XMLoadFloat3(&c.normal));
        if (!(XMVectorGetX(XMVector3Dot(facing, normals)) > 0.0f))
        {
          ++inward;
        }
      }
      Assert::IsTrue(inward == 0);
    }
  }

  TEST_METHOD(EveryVertexIsHeldByBonesThatExistWithWeightsThatAddUp)
  {
    for (const Neuron::CmoMesh* mesh : {&TestRig().Soldier(), &TestRig().Rifle()})
    {
      Neuron::SkinnedMeshData data;
      Assert::IsTrue(Neuron::MakeSkinnedMeshData(*mesh, data));
      Assert::IsTrue(data.boneCount == mesh->bones.size());
      for (const Neuron::SkinnedVertex& vertex : data.vertices)
      {
        float total = 0.0f;
        for (std::size_t slot = 0; slot < vertex.bones.size(); ++slot)
        {
          Assert::IsTrue(vertex.bones[slot] < data.boneCount);
          total += vertex.weights[slot];
        }
        Assert::AreEqual(1.0f, total, 1.0e-4f);
        Assert::AreEqual(1.0f, XMVectorGetX(XMVector3Length(XMLoadFloat3(&vertex.normal))), 1.0e-3f);
      }
    }
  }

  TEST_METHOD(TheUpperBodyIsTheSpineAndWhatHangsFromIt)
  {
    const Game::SoldierRig& rig = TestRig();
    const Neuron::CmoMesh& soldier = rig.Soldier();
    std::vector<bool> isUpper(soldier.bones.size(), false);
    for (const std::size_t bone : rig.UpperBody())
    {
      isUpper[bone] = true;
    }
    // Spine, Chest, Neck, Head, two arms of three bones, and the two sockets in the hands.
    Assert::IsTrue(rig.UpperBody().size() == 12);
    Assert::IsTrue(isUpper[rig.Spine()] && isUpper[rig.Chest()] && isUpper[rig.Head()] && isUpper[rig.RifleSocket()]);
    Assert::IsFalse(isUpper[rig.Hips()]);
    for (const wchar_t* leg : {L"Root", L"L_UpperLeg", L"R_LowerLeg", L"L_Foot", L"R_Foot"})
    {
      Assert::IsFalse(isUpper[static_cast<std::size_t>(Neuron::FindBone(soldier, leg))]);
    }
  }

  TEST_METHOD(ASoldierWithoutWhatTheAnimationNeedsIsRefused)
  {
    Game::SoldierRig rig;

    Neuron::CmoMesh noSocket = LoadRaw(L"soldier.cmo");
    noSocket.bones[static_cast<std::size_t>(Neuron::FindBone(noSocket, L"R_HandSocket"))].name = L"Elsewhere";
    Assert::IsFalse(Game::SoldierRig::Create(std::move(noSocket), LoadRaw(L"rifle_animated.cmo"), rig));

    Neuron::CmoMesh noSprint = LoadRaw(L"soldier.cmo");
    std::erase_if(noSprint.clips, [](const Neuron::CmoClip& _clip) { return _clip.name == L"Sprint"; });
    Assert::IsFalse(Game::SoldierRig::Create(std::move(noSprint), LoadRaw(L"rifle_animated.cmo"), rig));

    // The rifle for the soldier, which has no skeleton to animate.
    Assert::IsFalse(Game::SoldierRig::Create(RigidRifle(), LoadRaw(L"rifle_animated.cmo"), rig));

    Assert::IsFalse(Game::SoldierRig::Load("no-such-directory", rig));
  }

  TEST_METHOD(TheRifleWithoutBonesServesToo)
  {
    // It hangs from the hand as a palette of one.
    Game::SoldierRig rig;
    Assert::IsTrue(Game::SoldierRig::Create(LoadRaw(L"soldier.cmo"), RigidRifle(), rig));
    Assert::IsTrue(rig.Rifle().bones.empty());
    Assert::IsNull(rig.RifleReload());
  }

  TEST_METHOD(TheModelDirectoryIsFoundFromBelowAndNotFromOutside)
  {
    const std::filesystem::path found = Game::FindSoldierModelDirectory(FindGameAssetRoot());
    Assert::IsFalse(found.empty());
    Assert::IsTrue(found.parent_path().filename() == L"Assets");
    Assert::IsTrue(Game::FindSoldierModelDirectory(found / "tools") == found);
    Assert::IsTrue(Game::FindSoldierModelDirectory(found.root_path()).empty());
  }
};

} // namespace GameAppTests
