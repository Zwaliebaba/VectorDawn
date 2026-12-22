#include "pch.h"

#include "BonePose.h"
#include "TestCmo.h"

#include <cstddef>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

[[nodiscard]] Neuron::CmoMesh TestMesh()
{
  Neuron::CmoModel model;
  Assert::IsTrue(Neuron::ParseCmo(MakeTestCmo().bytes, model) == Neuron::CmoFault::None);
  return model.meshes.front();
}

// Where the tip bone's own +X points in the model, as an angle from the model's +X toward +Y.
[[nodiscard]] float TipAngleRadians(const Neuron::CmoMesh& _mesh, float _seconds, bool _loop)
{
  Neuron::BonePose pose;
  Neuron::SampleClip(_mesh, _mesh.clips[0], _seconds, _loop, pose);
  const DirectX::XMVECTOR pointing = DirectX::XMVector3Rotate(DirectX::g_XMIdentityR0, DirectX::XMLoadFloat4(&pose[1].rotation));
  return std::atan2(DirectX::XMVectorGetY(pointing), DirectX::XMVectorGetX(pointing));
}

constexpr float QUARTER_TURN_RADIANS = 1.57079633f;

} // namespace

TEST_CLASS(BonePoseTests)
{
public:
  TEST_METHOD(TheBindPoseLeavesEveryVertexWhereItWas)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Neuron::BonePose pose;
    std::vector<DirectX::XMFLOAT4X4> boneToModel;
    std::vector<DirectX::XMFLOAT4X4> palette;
    Neuron::BindPose(mesh, pose);
    Neuron::ComputeBoneMatrices(mesh, pose, boneToModel);
    Neuron::ComputeSkinPalette(mesh, boneToModel, DirectX::XMMatrixIdentity(), palette);
    Assert::IsTrue(palette.size() == 2);
    for (const DirectX::XMFLOAT4X4& matrix : palette)
    {
      DirectX::XMFLOAT3 moved;
      DirectX::XMStoreFloat3(&moved,
                             DirectX::XMVector3Transform(DirectX::XMVectorSet(2.0f, 1.0f, 0.5f, 0.0f), DirectX::XMLoadFloat4x4(&matrix)));
      Assert::AreEqual(2.0f, moved.x, 1.0e-6f);
      Assert::AreEqual(1.0f, moved.y, 1.0e-6f);
      Assert::AreEqual(0.5f, moved.z, 1.0e-6f);
    }
  }

  TEST_METHOD(APaletteCarriesTheModelIntoTheWorld)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Neuron::BonePose pose;
    std::vector<DirectX::XMFLOAT4X4> boneToModel;
    std::vector<DirectX::XMFLOAT4X4> palette;
    Neuron::BindPose(mesh, pose);
    Neuron::ComputeBoneMatrices(mesh, pose, boneToModel);
    Neuron::ComputeSkinPalette(mesh, boneToModel, Translation(10.0f, 0.0f, -5.0f), palette);
    DirectX::XMFLOAT3 moved;
    DirectX::XMStoreFloat3(&moved,
                           DirectX::XMVector3Transform(DirectX::XMVectorSet(2.0f, 1.0f, 0.0f, 0.0f), DirectX::XMLoadFloat4x4(&palette[1])));
    Assert::AreEqual(12.0f, moved.x, 1.0e-6f);
    Assert::AreEqual(-5.0f, moved.z, 1.0e-6f);
  }

  TEST_METHOD(AClipIsReadBetweenItsKeys)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Assert::AreEqual(0.0f, TipAngleRadians(mesh, 0.0f, false), 1.0e-5f);
    Assert::AreEqual(QUARTER_TURN_RADIANS * 0.25f, TipAngleRadians(mesh, 0.25f, false), 1.0e-5f);
    Assert::AreEqual(QUARTER_TURN_RADIANS, TipAngleRadians(mesh, 1.0f, false), 1.0e-5f);
  }

  TEST_METHOD(AClipThatDoesNotLoopHoldsItsEnds)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Assert::AreEqual(0.0f, TipAngleRadians(mesh, -3.0f, false), 1.0e-5f);
    Assert::AreEqual(QUARTER_TURN_RADIANS, TipAngleRadians(mesh, 3.0f, false), 1.0e-5f);
  }

  TEST_METHOD(AClipThatLoopsWrapsBothWays)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Assert::AreEqual(QUARTER_TURN_RADIANS * 0.25f, TipAngleRadians(mesh, 7.25f, true), 1.0e-4f);
    // A clock that runs backward plays the clip backward: a quarter before the start is three quarters in.
    Assert::AreEqual(QUARTER_TURN_RADIANS * 0.75f, TipAngleRadians(mesh, -0.25f, true), 1.0e-4f);
    Assert::AreEqual(QUARTER_TURN_RADIANS * 0.75f, TipAngleRadians(mesh, -5.25f, true), 1.0e-4f);
  }

  TEST_METHOD(ABoneTheClipLeavesAloneKeepsItsBindPose)
  {
    Neuron::CmoMesh mesh = TestMesh();
    mesh.bones[0].local.translation = {0.0f, 0.25f, 0.0f};
    Neuron::BonePose pose;
    Neuron::SampleClip(mesh, mesh.clips[0], 0.5f, false, pose);
    Assert::AreEqual(0.25f, pose[0].translation.y, 0.0f);
  }

  TEST_METHOD(AChildFollowsItsParent)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Neuron::BonePose pose;
    Neuron::BindPose(mesh, pose);
    pose[0].translation = {3.0f, 0.0f, 0.0f};
    pose[0].rotation = QUARTER_TURN_ABOUT_Z; // +Y, where the tip sits, swings round to -X
    std::vector<DirectX::XMFLOAT4X4> boneToModel;
    Neuron::ComputeBoneMatrices(mesh, pose, boneToModel);
    // Where a bone is in the model is the fourth row of its matrix.
    Assert::AreEqual(2.0f, boneToModel[1]._41, 1.0e-5f);
    Assert::AreEqual(0.0f, boneToModel[1]._42, 1.0e-5f);
  }

  TEST_METHOD(TwoPosesBlendBoneByBone)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Neuron::BonePose start;
    Neuron::BonePose end;
    Neuron::BonePose between;
    Neuron::SampleClip(mesh, mesh.clips[0], 0.0f, false, start);
    Neuron::SampleClip(mesh, mesh.clips[0], 1.0f, false, end);
    end[0].translation = {0.0f, 0.0f, 4.0f};
    Neuron::BlendPoses(start, end, 0.5f, between);
    Assert::IsTrue(between.size() == 2);
    Assert::AreEqual(2.0f, between[0].translation.z, 1.0e-6f);
    const DirectX::XMVECTOR pointing = DirectX::XMVector3Rotate(DirectX::g_XMIdentityR0, DirectX::XMLoadFloat4(&between[1].rotation));
    Assert::AreEqual(QUARTER_TURN_RADIANS * 0.5f, std::atan2(DirectX::XMVectorGetY(pointing), DirectX::XMVectorGetX(pointing)), 1.0e-5f);
  }
};

} // namespace NeuronClientTests
