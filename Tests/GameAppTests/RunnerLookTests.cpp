#include "pch.h"

#include "RunnerLook.h"
#include "SkinnedMeshData.h"
#include "TestRig.h"

#include <algorithm>
#include <cstddef>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

TEST_CLASS(RunnerLookTests)
{
public:
  TEST_METHOD(TheLightsAreWhiteAndNothingElseChanges)
  {
    const Neuron::CmoMesh& mesh = TestRunnerRig().Mesh();
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(mesh, data));
    const std::vector<Neuron::SkinnedMaterial> materials = Game::TintedMaterials(mesh, data.parts, Game::RunnerTints());
    Assert::IsTrue(materials.size() == data.parts.size());

    std::size_t lights = 0;
    for (std::size_t part = 0; part < materials.size(); ++part)
    {
      if (mesh.materials[mesh.subMeshes[part].materialIndex].name == L"Glow")
      {
        ++lights;
        // No side's color: the three parts of the light are within a tenth of each other.
        const auto [least, most] = std::minmax({materials[part].emissive.x, materials[part].emissive.y, materials[part].emissive.z});
        Assert::IsTrue(least > 0.8f && most - least < 0.1f);
      }
      else
      {
        Assert::AreEqual(data.parts[part].material.diffuse.y, materials[part].diffuse.y);
        Assert::AreEqual(data.parts[part].material.emissive.y, materials[part].emissive.y);
      }
    }
    Assert::IsTrue(lights > 0);
  }

  TEST_METHOD(TheLightsAreWeakAndFlicker)
  {
    float least = 1.0f;
    float most = 0.0f;
    for (int frame = 0; frame < 600; ++frame)
    {
      const float glow = Game::RunnerGlow(7, static_cast<float>(frame) / 60.0f, 0.0f);
      least = std::min(least, glow);
      most = std::max(most, glow);
    }
    Assert::IsTrue(least >= 0.0f && least < 0.2f);
    Assert::IsTrue(most > 0.4f && most < 0.6f);
    // The same moment of the same runner is the same light, and another runner flickers to its own rhythm.
    Assert::AreEqual(Game::RunnerGlow(7, 1.23f, 0.0f), Game::RunnerGlow(7, 1.23f, 0.0f));
    int differing = 0;
    for (int frame = 0; frame < 60; ++frame)
    {
      differing +=
        Game::RunnerGlow(7, static_cast<float>(frame) / 18.0f, 0.0f) != Game::RunnerGlow(8, static_cast<float>(frame) / 18.0f, 0.0f) ? 1
                                                                                                                                     : 0;
    }
    Assert::IsTrue(differing > 40);
  }

  TEST_METHOD(ABlowWoundUpBurnsBrighterUpToFull)
  {
    for (int frame = 0; frame < 60; ++frame)
    {
      const float seconds = static_cast<float>(frame) / 18.0f;
      Assert::IsTrue(Game::RunnerGlow(3, seconds, 0.5f) > Game::RunnerGlow(3, seconds, 0.0f));
      Assert::IsTrue(Game::RunnerGlow(3, seconds, 0.5f) >= 0.5f);
      Assert::AreEqual(1.0f, Game::RunnerGlow(3, seconds, 1.0f));
      Assert::AreEqual(1.0f, Game::RunnerGlow(3, seconds, 7.0f));
    }
  }

  TEST_METHOD(DimmingTurnsDownTheLightAndLeavesTheColor)
  {
    const std::vector<Neuron::SkinnedMaterial> materials{{.diffuse = {0.2f, 0.3f, 0.4f}, .emissive = {1.0f, 0.8f, 0.6f}},
                                                         {.diffuse = {0.5f, 0.5f, 0.5f}}};
    std::vector<Neuron::SkinnedMaterial> dimmed;
    Game::DimGlow(materials, 0.5f, dimmed);
    Assert::IsTrue(dimmed.size() == 2);
    Assert::AreEqual(0.5f, dimmed[0].emissive.x);
    Assert::AreEqual(0.4f, dimmed[0].emissive.y);
    Assert::AreEqual(0.3f, dimmed[0].diffuse.y);
    Assert::AreEqual(0.0f, dimmed[1].emissive.x);
    Game::DimGlow(materials, 0.0f, dimmed);
    Assert::AreEqual(0.0f, dimmed[0].emissive.x);
  }
};

} // namespace GameAppTests
