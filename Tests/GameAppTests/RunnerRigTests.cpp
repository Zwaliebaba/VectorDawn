#include "pch.h"

#include "BonePose.h"
#include "RunnerRig.h"
#include "SkinnedMeshData.h"
#include "TestRig.h"
#include "Tuning.h"

#include <algorithm>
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

[[nodiscard]] float LengthSeconds(Game::RunnerClip _clip)
{
  const Neuron::CmoClip& clip = TestRunnerRig().Clip(_clip);
  return clip.endSeconds - clip.startSeconds;
}

// Where a bone is in the model at a moment of a clip: the fourth row of its matrix.
[[nodiscard]] XMFLOAT3 BoneAt(Game::RunnerClip _clip, float _seconds, const wchar_t* _bone)
{
  const Neuron::CmoMesh& mesh = TestRunnerRig().Mesh();
  Neuron::BonePose pose;
  std::vector<XMFLOAT4X4> boneToModel;
  Neuron::SampleClip(mesh, TestRunnerRig().Clip(_clip), TestRunnerRig().Clip(_clip).startSeconds + _seconds, false, pose);
  Neuron::ComputeBoneMatrices(mesh, pose, boneToModel);
  const std::int32_t bone = Neuron::FindBone(mesh, _bone);
  Assert::IsTrue(bone >= 0);
  const XMFLOAT4X4& matrix = boneToModel[static_cast<std::size_t>(bone)];
  return {matrix._41, matrix._42, matrix._43};
}

} // namespace

TEST_CLASS(RunnerRigTests)
{
public:
  TEST_METHOD(TheModelIsWhatItsNotesSayItIs)
  {
    // Design/Art/Model/README.md, "The runner": 18 bones, lights in a material named Glow, 5 clips of these lengths.
    // How many other materials it has is the model's own business, and has changed before.
    const Game::RunnerRig& rig = TestRunnerRig();
    Assert::IsTrue(rig.Mesh().bones.size() == 18);
    Assert::IsTrue(
      std::ranges::any_of(rig.Mesh().materials, [](const Neuron::CmoMaterial& _material) { return _material.name == L"Glow"; }));
    Assert::IsTrue(rig.Mesh().clips.size() == Game::RUNNER_CLIP_COUNT);
    Assert::AreEqual(2.0f, LengthSeconds(Game::RunnerClip::Idle), 0.02f);
    Assert::AreEqual(0.4f, LengthSeconds(Game::RunnerClip::Run), 0.02f);
    Assert::AreEqual(1.0f, LengthSeconds(Game::RunnerClip::Strike), 0.02f);
    Assert::AreEqual(0.15f, LengthSeconds(Game::RunnerClip::Flinch), 0.02f);
    Assert::AreEqual(1.0f, LengthSeconds(Game::RunnerClip::Death), 0.02f);
  }

  TEST_METHOD(ItLaysOutForTheSkinnedPipeline)
  {
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(TestRunnerRig().Mesh(), data));
    Assert::IsTrue(data.parts.size() == TestRunnerRig().Mesh().subMeshes.size());
  }

  TEST_METHOD(ItRunsOnAllFoursFacingTheWayASoldierDoes)
  {
    // The head leads toward +Z (ADR-007) and stays inside the box shots are tested against.
    const XMFLOAT3 head = BoneAt(Game::RunnerClip::Run, 0.0f, L"Head");
    const XMFLOAT3 hips = BoneAt(Game::RunnerClip::Run, 0.0f, L"Hips");
    Assert::IsTrue(head.z > hips.z + 0.3f);
    Assert::IsTrue(head.y < Game::RUNNER_HEIGHT_METERS + 0.1f);
    Assert::IsTrue(hips.y < Game::RUNNER_HEIGHT_METERS);
  }

  TEST_METHOD(TheStrikeRaisesAnArmBeforeItLands)
  {
    // The notes: the arm is highest at 0.27 to 0.3 s and the hit is at 0.4 s. One hand goes well above the body and comes down.
    const auto highestHand = [](float _seconds)
    { return std::max(BoneAt(Game::RunnerClip::Strike, _seconds, L"L_Hand").y, BoneAt(Game::RunnerClip::Strike, _seconds, L"R_Hand").y); };
    Assert::IsTrue(highestHand(0.28f) > Game::RUNNER_HEIGHT_METERS);
    Assert::IsTrue(highestHand(Game::RUNNER_STRIKE_LANDS_SECONDS) < highestHand(0.28f) - 0.3f);
    Assert::IsTrue(highestHand(0.0f) < 0.5f);
  }

  TEST_METHOD(AMeshWithoutTheClipsIsRefused)
  {
    Neuron::CmoMesh mesh = TestRunnerRig().Mesh();
    mesh.clips.pop_back();
    Game::RunnerRig rig;
    Assert::IsFalse(Game::RunnerRig::Create(std::move(mesh), rig));
    Assert::IsFalse(Game::RunnerRig::Load(std::filesystem::path("no-such-directory"), rig));
  }
};

} // namespace GameAppTests
