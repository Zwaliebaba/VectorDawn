#include "pch.h"

#include "SkinnedMeshData.h"
#include "TestCmo.h"

#include <cstddef>
#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

[[nodiscard]] Neuron::CmoMesh TestMesh(const TestCmo::Desc& _desc = {})
{
  Neuron::CmoModel model;
  Assert::IsTrue(Neuron::ParseCmo(MakeTestCmo(_desc).bytes, model) == Neuron::CmoFault::None);
  return model.meshes.front();
}

} // namespace

TEST_CLASS(SkinnedMeshDataTests)
{
public:
  TEST_METHOD(AMeshIsLaidOutAsVerticesIndicesAndParts)
  {
    const Neuron::CmoMesh mesh = TestMesh();
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(mesh, data));
    Assert::IsTrue(data.vertices.size() == 4 && data.indices.size() == 6 && data.parts.size() == 1);
    Assert::IsTrue(data.boneCount == 2);
    Assert::IsTrue(data.indices == mesh.indexBuffers[0]);

    Assert::AreEqual(2.0f, data.vertices[2].position.x, 0.0f);
    Assert::AreEqual(-1.0f, data.vertices[2].normal.z, 0.0f);
    Assert::IsTrue(data.vertices[2].bones[0] == 1 && data.vertices[0].bones[0] == 0);
    Assert::AreEqual(1.0f, data.vertices[2].weights[0], 0.0f);
    Assert::AreEqual(0.0f, data.vertices[2].weights[1], 0.0f);

    Assert::IsTrue(data.parts[0].firstIndex == 0 && data.parts[0].indexCount == 6);
    Assert::AreEqual(0.2f, data.parts[0].material.diffuse.x, 0.0f);
    Assert::AreEqual(0.6f, data.parts[0].material.diffuse.z, 0.0f);
    Assert::AreEqual(0.5f, data.parts[0].material.specular.y, 0.0f);
    Assert::AreEqual(32.0f, data.parts[0].material.specularPower, 0.0f);
    Assert::AreEqual(0.25f, data.parts[0].material.emissive.x, 0.0f);
  }

  TEST_METHOD(SeveralBuffersBecomeOneAndTheIndicesFollow)
  {
    // A second vertex buffer and a second part that draws one triangle of it, out of the same index buffer.
    Neuron::CmoMesh mesh = TestMesh();
    mesh.vertexBuffers.push_back(mesh.vertexBuffers[0]);
    mesh.skinning.push_back(mesh.skinning[0]);
    mesh.vertexBuffers[1][0].position.x = 9.0f;
    mesh.subMeshes.push_back({.materialIndex = 0, .indexBufferIndex = 0, .vertexBufferIndex = 1, .startIndex = 3, .triangleCount = 1});

    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(mesh, data));
    Assert::IsTrue(data.vertices.size() == 8 && data.indices.size() == 9 && data.parts.size() == 2);
    Assert::IsTrue(data.parts[1].firstIndex == 6 && data.parts[1].indexCount == 3);
    // The file's indices 0, 2, 1 into the second buffer are 4, 6, 5 into the one buffer.
    Assert::IsTrue(data.indices[6] == 4 && data.indices[7] == 6 && data.indices[8] == 5);
    Assert::AreEqual(9.0f, data.vertices[data.indices[6]].position.x, 0.0f);
  }

  TEST_METHOD(AMeshWithoutASkeletonHangsFromOneBone)
  {
    const Neuron::CmoMesh mesh = TestMesh({.skeleton = false, .skinning = false});
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(mesh, data));
    Assert::IsTrue(data.boneCount == 1);
    for (const Neuron::SkinnedVertex& vertex : data.vertices)
    {
      Assert::IsTrue(vertex.bones[0] == 0);
      Assert::AreEqual(1.0f, vertex.weights[0], 0.0f);
      Assert::AreEqual(0.0f, vertex.weights[1] + vertex.weights[2] + vertex.weights[3], 0.0f);
    }
  }

  TEST_METHOD(MoreBonesThanThePaletteHoldsAreRefused)
  {
    Neuron::CmoMesh mesh = TestMesh();
    const Neuron::CmoBone another = mesh.bones[1];
    mesh.bones.resize(Neuron::MAX_SKIN_BONES, another);
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(mesh, data));
    mesh.bones.push_back(another);
    Assert::IsFalse(Neuron::MakeSkinnedMeshData(mesh, data));
    Assert::IsTrue(data.vertices.empty() && data.indices.empty() && data.parts.empty());
  }

  TEST_METHOD(MoreVerticesThanAnIndexReachesAreRefused)
  {
    Neuron::CmoMesh mesh = TestMesh();
    const Neuron::CmoVertex vertex = mesh.vertexBuffers[0][0];
    const Neuron::CmoSkinWeights weights = mesh.skinning[0][0];
    mesh.vertexBuffers[0].resize(65536, vertex);
    mesh.skinning[0].resize(65536, weights);
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(mesh, data));
    mesh.vertexBuffers[0].push_back(vertex);
    mesh.skinning[0].push_back(weights);
    Assert::IsFalse(Neuron::MakeSkinnedMeshData(mesh, data));
  }

  TEST_METHOD(AMeshThatWasPutTogetherWrongIsRefusedAndNotReadPastItsEnd)
  {
    // A mesh from the reader cannot look like these. One built or edited in code can.
    Neuron::SkinnedMeshData data;

    Neuron::CmoMesh badIndex = TestMesh();
    badIndex.indexBuffers[0][1] = 4;
    Assert::IsFalse(Neuron::MakeSkinnedMeshData(badIndex, data));

    Neuron::CmoMesh badRun = TestMesh();
    badRun.subMeshes[0].triangleCount = 3;
    Assert::IsFalse(Neuron::MakeSkinnedMeshData(badRun, data));

    Neuron::CmoMesh badBuffer = TestMesh();
    badBuffer.subMeshes[0].vertexBufferIndex = 1;
    Assert::IsFalse(Neuron::MakeSkinnedMeshData(badBuffer, data));

    Neuron::CmoMesh badSkin = TestMesh();
    badSkin.skinning[0].pop_back();
    Assert::IsFalse(Neuron::MakeSkinnedMeshData(badSkin, data));

    Neuron::CmoMesh badBone = TestMesh();
    badBone.skinning[0][0].bones[3] = static_cast<std::uint32_t>(Neuron::MAX_SKIN_BONES);
    Assert::IsFalse(Neuron::MakeSkinnedMeshData(badBone, data));
  }
};

} // namespace NeuronClientTests
