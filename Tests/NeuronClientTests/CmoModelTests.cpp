#include "pch.h"

#include "BonePose.h"
#include "CmoModel.h"
#include "SkinnedMeshData.h"
#include "TestCmo.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

[[nodiscard]] Neuron::CmoFault Parse(const TestCmo& _cmo)
{
  Neuron::CmoModel model;
  const Neuron::CmoFault fault = Neuron::ParseCmo(_cmo.bytes, model);
  // A refused file leaves nothing behind.
  Assert::IsTrue(fault == Neuron::CmoFault::None || model.meshes.empty());
  return fault;
}

[[nodiscard]] Neuron::CmoMesh ParseMesh(const TestCmo& _cmo = MakeTestCmo())
{
  Neuron::CmoModel model;
  Assert::IsTrue(Neuron::ParseCmo(_cmo.bytes, model) == Neuron::CmoFault::None);
  Assert::IsTrue(model.meshes.size() == 1);
  return model.meshes.front();
}

// The way a triangle faces by the rule both conventions share: counter-clockwise in a right-handed
// space and clockwise in a left-handed one give the same cross product.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV FacingOf(const Neuron::CmoMesh& _mesh, std::size_t _triangle)
{
  const std::vector<std::uint16_t>& indices = _mesh.indexBuffers[0];
  const std::vector<Neuron::CmoVertex>& vertices = _mesh.vertexBuffers[0];
  const DirectX::XMVECTOR first = DirectX::XMLoadFloat3(&vertices[indices[_triangle * 3]].position);
  const DirectX::XMVECTOR second = DirectX::XMLoadFloat3(&vertices[indices[_triangle * 3 + 1]].position);
  const DirectX::XMVECTOR third = DirectX::XMLoadFloat3(&vertices[indices[_triangle * 3 + 2]].position);
  return DirectX::XMVector3Normalize(
    DirectX::XMVector3Cross(DirectX::XMVectorSubtract(second, first), DirectX::XMVectorSubtract(third, first)));
}

// Where the skin puts a vertex of the first buffer in a pose.
[[nodiscard]] DirectX::XMFLOAT3 Skinned(const Neuron::CmoMesh& _mesh, const Neuron::BonePose& _pose, std::size_t _vertex)
{
  std::vector<DirectX::XMFLOAT4X4> boneToModel;
  std::vector<DirectX::XMFLOAT4X4> palette;
  Neuron::ComputeBoneMatrices(_mesh, _pose, boneToModel);
  Neuron::ComputeSkinPalette(_mesh, boneToModel, DirectX::XMMatrixIdentity(), palette);
  const Neuron::CmoSkinWeights& skin = _mesh.skinning[0][_vertex];
  const DirectX::XMVECTOR position = DirectX::XMLoadFloat3(&_mesh.vertexBuffers[0][_vertex].position);
  DirectX::XMVECTOR blended = DirectX::XMVectorZero();
  for (std::size_t slot = 0; slot < skin.bones.size(); ++slot)
  {
    const DirectX::XMVECTOR moved = DirectX::XMVector3Transform(position, DirectX::XMLoadFloat4x4(&palette[skin.bones[slot]]));
    blended = DirectX::XMVectorAdd(blended, DirectX::XMVectorScale(moved, skin.weights[slot]));
  }
  DirectX::XMFLOAT3 result;
  DirectX::XMStoreFloat3(&result, blended);
  return result;
}

} // namespace

TEST_CLASS(CmoModelTests)
{
public:
  TEST_METHOD(AFileIsReadAsItWasWritten)
  {
    const Neuron::CmoMesh mesh = ParseMesh();
    Assert::IsTrue(mesh.name == L"Square");

    Assert::IsTrue(mesh.materials.size() == 1);
    Assert::IsTrue(mesh.materials[0].name == L"Paint");
    Assert::AreEqual(0.4f, mesh.materials[0].diffuse[1], 0.0f);
    Assert::AreEqual(32.0f, mesh.materials[0].specularPower, 0.0f);
    Assert::AreEqual(0.25f, mesh.materials[0].emissive[2], 0.0f);

    Assert::IsTrue(mesh.subMeshes.size() == 1 && mesh.subMeshes[0].triangleCount == 2);
    Assert::IsTrue(mesh.indexBuffers.size() == 1 && mesh.indexBuffers[0].size() == 6);
    Assert::IsTrue(mesh.vertexBuffers.size() == 1 && mesh.vertexBuffers[0].size() == 4);
    Assert::AreEqual(2.0f, mesh.vertexBuffers[0][2].position.x, 0.0f);
    Assert::AreEqual(-1.0f, mesh.vertexBuffers[0][2].normal.z, 0.0f);
    Assert::IsTrue(mesh.skinning.size() == 1 && mesh.skinning[0][3].bones[0] == 1);
    Assert::AreEqual(1.0f, mesh.boundsMin.x, 0.0f);
    Assert::AreEqual(2.0f, mesh.boundsMax.x, 0.0f);

    Assert::IsTrue(mesh.bones.size() == 2);
    Assert::IsTrue(mesh.bones[0].parent == -1 && mesh.bones[1].parent == 0);
    Assert::AreEqual(1.0f, mesh.bones[1].local.translation.y, 0.0f);
    Assert::IsTrue(Neuron::FindBone(mesh, L"Tip") == 1);
    Assert::IsTrue(Neuron::FindBone(mesh, L"Tail") == -1);

    const Neuron::CmoClip* const wave = Neuron::FindClip(mesh, L"Wave");
    Assert::IsNotNull(wave);
    Assert::IsNull(Neuron::FindClip(mesh, L"Walk"));
    Assert::AreEqual(1.0f, wave->endSeconds, 0.0f);
    Assert::IsTrue(wave->tracks.size() == 2 && wave->tracks[0].empty() && wave->tracks[1].size() == 2);
    // The file held the later key first.
    Assert::AreEqual(0.0f, wave->tracks[1][0].seconds, 0.0f);
    Assert::AreEqual(1.0f, wave->tracks[1][1].seconds, 0.0f);
  }

  TEST_METHOD(BonesComeParentsFirstWhateverTheFileSays)
  {
    // The same skeleton with the child written before its parent.
    TestCmo cmo = MakeTestCmo();
    cmo.Patch(cmo.rootParentAt, std::int32_t{1});
    cmo.Patch(cmo.tipParentAt, std::int32_t{-1});
    const Neuron::CmoMesh mesh = ParseMesh(cmo);
    Assert::IsTrue(mesh.boneOrder.size() == 2 && mesh.boneOrder[0] == 1 && mesh.boneOrder[1] == 0);
  }

  TEST_METHOD(AFileCutShortAnywhereIsRefused)
  {
    const TestCmo whole = MakeTestCmo();
    for (std::size_t kept = 0; kept < whole.bytes.size(); ++kept)
    {
      Neuron::CmoModel model;
      const Neuron::CmoFault fault = Neuron::ParseCmo(std::span(whole.bytes).first(kept), model);
      Assert::IsTrue(fault != Neuron::CmoFault::None);
      Assert::IsTrue(model.meshes.empty());
    }
  }

  TEST_METHOD(BytesAfterTheLastMeshAreRefused)
  {
    TestCmo cmo = MakeTestCmo();
    cmo.Put(std::uint8_t{0});
    Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::TrailingBytes);
  }

  TEST_METHOD(ACountLargerThanTheFileIsRefusedBeforeItIsBelieved)
  {
    // Four billion vertices, in a file of a few hundred bytes. Nothing of that size may be reserved.
    TestCmo cmo = MakeTestCmo();
    cmo.Patch(cmo.firstPositionAt - sizeof(std::uint32_t), std::numeric_limits<std::uint32_t>::max());
    Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::Truncated);
  }

  TEST_METHOD(AnIndexPastTheVerticesIsRefused)
  {
    TestCmo cmo = MakeTestCmo();
    cmo.Patch(cmo.firstIndexAt + 4 * sizeof(std::uint16_t), std::uint16_t{4});
    Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::IndexOutOfRange);
  }

  TEST_METHOD(APartPastItsBuffersIsRefused)
  {
    TestCmo tooManyTriangles = MakeTestCmo();
    tooManyTriangles.Patch(tooManyTriangles.subMeshTriangleCountAt, std::uint32_t{3});
    Assert::IsTrue(Parse(tooManyTriangles) == Neuron::CmoFault::SubMeshOutOfRange);

    // A count that would wrap around if the run of indices were worked out in 32 bits.
    TestCmo wrapping = MakeTestCmo();
    wrapping.Patch(wrapping.subMeshTriangleCountAt, std::uint32_t{0x55555556U});
    Assert::IsTrue(Parse(wrapping) == Neuron::CmoFault::SubMeshOutOfRange);

    TestCmo noSuchMaterial = MakeTestCmo();
    noSuchMaterial.Patch(noSuchMaterial.subMeshMaterialAt, std::uint32_t{1});
    Assert::IsTrue(Parse(noSuchMaterial) == Neuron::CmoFault::SubMeshOutOfRange);

    TestCmo noSuchIndexBuffer = MakeTestCmo();
    noSuchIndexBuffer.Patch(noSuchIndexBuffer.subMeshMaterialAt + sizeof(std::uint32_t), std::uint32_t{7});
    Assert::IsTrue(Parse(noSuchIndexBuffer) == Neuron::CmoFault::SubMeshOutOfRange);

    TestCmo noSuchVertexBuffer = MakeTestCmo();
    noSuchVertexBuffer.Patch(noSuchVertexBuffer.subMeshMaterialAt + 2 * sizeof(std::uint32_t), std::uint32_t{1});
    Assert::IsTrue(Parse(noSuchVertexBuffer) == Neuron::CmoFault::SubMeshOutOfRange);

    // A part that starts in the middle of a triangle.
    TestCmo offBeat = MakeTestCmo();
    offBeat.Patch(offBeat.subMeshStartIndexAt, std::uint32_t{1});
    offBeat.Patch(offBeat.subMeshTriangleCountAt, std::uint32_t{1});
    Assert::IsTrue(Parse(offBeat) == Neuron::CmoFault::SubMeshOutOfRange);
  }

  TEST_METHOD(ASkinBonePastTheSkeletonIsRefused)
  {
    TestCmo cmo = MakeTestCmo();
    cmo.Patch(cmo.firstSkinBoneAt, std::uint32_t{2});
    Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::BoneIndexOutOfRange);

    // An unused slot counts too: the shader reads the matrix whatever the weight is.
    TestCmo unusedSlot = MakeTestCmo();
    unusedSlot.Patch(unusedSlot.firstSkinBoneAt + 3 * sizeof(std::uint32_t), std::uint32_t{0xFFFFFFFFU});
    Assert::IsTrue(Parse(unusedSlot) == Neuron::CmoFault::BoneIndexOutOfRange);
  }

  TEST_METHOD(ASkinWithoutASkeletonIsRefused)
  {
    Assert::IsTrue(Parse(MakeTestCmo({.skeleton = false, .skinning = true})) == Neuron::CmoFault::SkinningMismatch);
    Assert::IsTrue(Parse(MakeTestCmo({.skeleton = false, .skinning = false})) == Neuron::CmoFault::None);
    Assert::IsTrue(Parse(MakeTestCmo({.skeleton = true, .skinning = false})) == Neuron::CmoFault::None);
  }

  TEST_METHOD(ASkinThatDoesNotPairWithTheVerticesIsRefused)
  {
    // Three sets of weights for four vertices. The file is made a set shorter so that the rest still lines up.
    TestCmo cmo = MakeTestCmo();
    cmo.Patch(cmo.firstSkinBoneAt - sizeof(std::uint32_t), std::uint32_t{3});
    cmo.bytes.erase(cmo.bytes.begin() + static_cast<std::ptrdiff_t>(cmo.firstSkinBoneAt),
                    cmo.bytes.begin() + static_cast<std::ptrdiff_t>(cmo.firstSkinBoneAt + 32));
    Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::SkinningMismatch);
  }

  TEST_METHOD(ASkinWeightThatIsNotAShareIsRefused)
  {
    for (const float weight : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -0.5f, 1.5f})
    {
      TestCmo cmo = MakeTestCmo();
      cmo.Patch(cmo.firstSkinWeightAt, weight);
      Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::BadWeights);
    }
  }

  TEST_METHOD(ABoneWhoseParentIsNotABoneIsRefused)
  {
    for (const std::int32_t parent : {2, -2, std::numeric_limits<std::int32_t>::max(), std::numeric_limits<std::int32_t>::min()})
    {
      TestCmo cmo = MakeTestCmo();
      cmo.Patch(cmo.tipParentAt, parent);
      Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::BadHierarchy);
    }
  }

  TEST_METHOD(BonesThatAreEachOthersParentsAreRefused)
  {
    TestCmo circle = MakeTestCmo();
    circle.Patch(circle.rootParentAt, std::int32_t{1});
    Assert::IsTrue(Parse(circle) == Neuron::CmoFault::BadHierarchy);

    TestCmo ownParent = MakeTestCmo();
    ownParent.Patch(ownParent.tipParentAt, std::int32_t{1});
    Assert::IsTrue(Parse(ownParent) == Neuron::CmoFault::BadHierarchy);
  }

  TEST_METHOD(AKeyForABoneThatIsNotThereIsRefused)
  {
    TestCmo cmo = MakeTestCmo();
    cmo.Patch(cmo.firstKeyBoneAt, std::uint32_t{2});
    Assert::IsTrue(Parse(cmo) == Neuron::CmoFault::BoneIndexOutOfRange);
  }

  TEST_METHOD(AClipWhoseTimesMakeNoSenseIsRefused)
  {
    TestCmo backward = MakeTestCmo();
    backward.Patch(backward.clipStartAt, 2.0f);
    Assert::IsTrue(Parse(backward) == Neuron::CmoFault::BadClip);

    TestCmo endless = MakeTestCmo();
    endless.Patch(endless.clipStartAt + sizeof(float), std::numeric_limits<float>::infinity());
    Assert::IsTrue(Parse(endless) == Neuron::CmoFault::BadClip);

    TestCmo keyAtNoTime = MakeTestCmo();
    keyAtNoTime.Patch(keyAtNoTime.firstKeyTimeAt, std::numeric_limits<float>::quiet_NaN());
    Assert::IsTrue(Parse(keyAtNoTime) == Neuron::CmoFault::BadClip);
  }

  TEST_METHOD(AMatrixWithoutARotationIsRefused)
  {
    TestCmo flatBone = MakeTestCmo();
    flatBone.Patch(flatBone.tipLocalMatrixAt, 0.0f);
    Assert::IsTrue(Parse(flatBone) == Neuron::CmoFault::BadTransform);

    TestCmo flatKey = MakeTestCmo();
    flatKey.Patch(flatKey.firstKeyMatrixAt + 10 * sizeof(float), std::numeric_limits<float>::quiet_NaN());
    Assert::IsTrue(Parse(flatKey) == Neuron::CmoFault::BadTransform);

    TestCmo vertexNowhere = MakeTestCmo();
    vertexNowhere.Patch(vertexNowhere.firstPositionAt, std::numeric_limits<float>::quiet_NaN());
    Assert::IsTrue(Parse(vertexNowhere) == Neuron::CmoFault::BadTransform);
  }

  TEST_METHOD(NoSpoiledByteGetsPastTheReaderAndBreaksWhatUsesTheModel)
  {
    // Every byte of the file in turn is set to each of a few values. Whatever the reader makes of the
    // result, it either refuses it or hands back a model that the code downstream can use blind.
    const TestCmo whole = MakeTestCmo();
    std::size_t accepted = 0;
    for (std::size_t at = 0; at < whole.bytes.size(); ++at)
    {
      for (const std::uint8_t value : {std::uint8_t{0x00}, std::uint8_t{0x01}, std::uint8_t{0x7F}, std::uint8_t{0xFF}})
      {
        TestCmo spoiled = whole;
        spoiled.bytes[at] = static_cast<std::byte>(value);
        Neuron::CmoModel model;
        if (Neuron::ParseCmo(spoiled.bytes, model) != Neuron::CmoFault::None)
        {
          Assert::IsTrue(model.meshes.empty());
          continue;
        }
        ++accepted;
        for (Neuron::CmoMesh& mesh : model.meshes)
        {
          Neuron::SkinnedMeshData data;
          Assert::IsTrue(Neuron::MakeSkinnedMeshData(mesh, data));
          for (const std::uint16_t index : data.indices)
          {
            Assert::IsTrue(index < data.vertices.size());
          }
          for (const Neuron::SkinnedVertex& vertex : data.vertices)
          {
            for (const std::uint8_t bone : vertex.bones)
            {
              Assert::IsTrue(bone < data.boneCount);
            }
          }
          Neuron::BonePose pose;
          std::vector<DirectX::XMFLOAT4X4> boneToModel;
          std::vector<DirectX::XMFLOAT4X4> palette;
          for (const Neuron::CmoClip& clip : mesh.clips)
          {
            Neuron::SampleClip(mesh, clip, 0.5f, true, pose);
            Neuron::ComputeBoneMatrices(mesh, pose, boneToModel);
            Neuron::ComputeSkinPalette(mesh, boneToModel, DirectX::XMMatrixIdentity(), palette);
            Assert::IsTrue(palette.size() == mesh.bones.size());
          }
          Neuron::MirrorX(mesh);
        }
      }
    }
    // Most bytes are colors, positions and names, which may hold anything.
    Assert::IsTrue(accepted > whole.bytes.size());
  }

  TEST_METHOD(AMissingFileIsAFaultAndNotACrash)
  {
    Neuron::CmoModel model;
    Assert::IsTrue(Neuron::LoadCmo("no-such-directory/no-such-file.cmo", model) == Neuron::CmoFault::CannotOpen);
    Assert::IsTrue(model.meshes.empty());
  }

  TEST_METHOD(AMirrorSwapsLeftAndRightAndKeepsTheFrontInFront)
  {
    Neuron::CmoMesh mesh = ParseMesh();
    Assert::AreEqual(-1.0f, DirectX::XMVectorGetZ(FacingOf(mesh, 0)), 1.0e-6f);

    Neuron::MirrorX(mesh);
    Assert::AreEqual(-1.0f, mesh.vertexBuffers[0][0].position.x, 0.0f);
    Assert::AreEqual(-2.0f, mesh.vertexBuffers[0][1].position.x, 0.0f);
    Assert::AreEqual(-2.0f, mesh.boundsMin.x, 0.0f);
    Assert::AreEqual(-1.0f, mesh.boundsMax.x, 0.0f);
    // Both triangles still face the way their normals say, by the left-handed world's clockwise rule.
    for (std::size_t triangle = 0; triangle < 2; ++triangle)
    {
      Assert::AreEqual(-1.0f, DirectX::XMVectorGetZ(FacingOf(mesh, triangle)), 1.0e-6f);
      Assert::AreEqual(
        1.0f,
        DirectX::XMVectorGetX(DirectX::XMVector3Dot(FacingOf(mesh, triangle), DirectX::XMLoadFloat3(&mesh.vertexBuffers[0][0].normal))),
        1.0e-6f);
    }
  }

  TEST_METHOD(AMirroredSkeletonMovesTheMirroredMeshTheMirroredWay)
  {
    const Neuron::CmoMesh original = ParseMesh();
    Neuron::CmoMesh mirrored = original;
    Neuron::MirrorX(mirrored);

    Neuron::BonePose pose;
    Neuron::BonePose mirroredPose;
    for (const float seconds : {0.0f, 0.3f, 1.0f})
    {
      Neuron::SampleClip(original, original.clips[0], seconds, false, pose);
      Neuron::SampleClip(mirrored, mirrored.clips[0], seconds, false, mirroredPose);
      for (std::size_t vertex = 0; vertex < 4; ++vertex)
      {
        const DirectX::XMFLOAT3 expected = Skinned(original, pose, vertex);
        const DirectX::XMFLOAT3 actual = Skinned(mirrored, mirroredPose, vertex);
        Assert::AreEqual(-expected.x, actual.x, 1.0e-5f);
        Assert::AreEqual(expected.y, actual.y, 1.0e-5f);
        Assert::AreEqual(expected.z, actual.z, 1.0e-5f);
      }
    }
    // And the pose does move something: the corner at (2, 1) swings about the tip bone at (0, 1).
    Neuron::SampleClip(original, original.clips[0], 1.0f, false, pose);
    Assert::AreEqual(0.0f, Skinned(original, pose, 2).x, 1.0e-5f);
    Assert::AreEqual(3.0f, Skinned(original, pose, 2).y, 1.0e-5f);
  }

  TEST_METHOD(MirroringTwiceChangesNothing)
  {
    const Neuron::CmoMesh original = ParseMesh();
    Neuron::CmoMesh twice = original;
    Neuron::MirrorX(twice);
    Neuron::MirrorX(twice);
    Assert::IsTrue(twice.indexBuffers == original.indexBuffers);
    for (std::size_t vertex = 0; vertex < 4; ++vertex)
    {
      Assert::AreEqual(original.vertexBuffers[0][vertex].position.x, twice.vertexBuffers[0][vertex].position.x, 0.0f);
    }
    Assert::AreEqual(original.bones[1].local.translation.y, twice.bones[1].local.translation.y, 0.0f);
    Assert::AreEqual(original.clips[0].tracks[1][1].transform.rotation.z, twice.clips[0].tracks[1][1].transform.rotation.z, 0.0f);
    Assert::AreEqual(original.bones[1].inverseBind.m[3][1], twice.bones[1].inverseBind.m[3][1], 0.0f);
  }
};

} // namespace NeuronClientTests
