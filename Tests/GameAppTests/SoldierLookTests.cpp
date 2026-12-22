#include "pch.h"

#include "SkinnedMeshData.h"
#include "SoldierLook.h"
#include "TestRig.h"

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

[[nodiscard]] bool SameColor(const DirectX::XMFLOAT3& _a, const DirectX::XMFLOAT3& _b)
{
  return _a.x == _b.x && _a.y == _b.y && _a.z == _b.z;
}

[[nodiscard]] std::wstring_view NameOfPart(const Neuron::CmoMesh& _mesh, std::size_t _part)
{
  return _mesh.materials[_mesh.subMeshes[_part].materialIndex].name;
}

[[nodiscard]] const Game::MaterialTint* TintNamed(Game::SoldierSide _side, std::wstring_view _name)
{
  const std::span<const Game::MaterialTint> tints = Game::TintsOf(_side);
  const auto found = std::ranges::find(tints, _name, &Game::MaterialTint::name);
  return found == tints.end() ? nullptr : &*found;
}

} // namespace

TEST_CLASS(SoldierLookTests)
{
public:
  TEST_METHOD(TheTwoSidesWearDifferentLights)
  {
    // The player's own soldier is the model as authored, in the green of the concept art.
    Assert::IsTrue(Game::TintsOf(Game::SoldierSide::Own).empty());
    const Neuron::CmoMesh& soldier = TestRig().Soldier();
    const auto authored = std::ranges::find(soldier.materials, std::wstring_view(L"Glow"), &Neuron::CmoMaterial::name);
    Assert::IsTrue(authored != soldier.materials.end());
    Assert::IsTrue(authored->emissive[1] > authored->emissive[0] + 0.3f);

    // Everyone else wears red.
    const Game::MaterialTint* const hostile = TintNamed(Game::SoldierSide::Hostile, L"Glow");
    Assert::IsNotNull(hostile);
    Assert::IsTrue(hostile->emissive.x > hostile->emissive.y + 0.5f);
    Assert::IsTrue(hostile->emissive.x > hostile->emissive.z + 0.5f);
  }

  TEST_METHOD(TheRealSoldierAndRifleHaveTheMaterialsTheTintsName)
  {
    // A tint whose name the model does not carry would change nothing, and nobody would be told.
    const Neuron::CmoMesh& soldier = TestRig().Soldier();
    const Neuron::CmoMesh& rifle = TestRig().Rifle();
    for (const Game::MaterialTint& tint : Game::TintsOf(Game::SoldierSide::Hostile))
    {
      Assert::IsTrue(std::ranges::find(soldier.materials, tint.name, &Neuron::CmoMaterial::name) != soldier.materials.end());
    }
    Assert::IsTrue(std::ranges::find(rifle.materials, std::wstring_view(L"Glow"), &Neuron::CmoMaterial::name) != rifle.materials.end());
  }

  TEST_METHOD(ATintRecolorsThePartsOfItsMaterialAndNoOthers)
  {
    const Neuron::CmoMesh& soldier = TestRig().Soldier();
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(soldier, data));
    const std::vector<Neuron::SkinnedMaterial> hostile =
      Game::TintedMaterials(soldier, data.parts, Game::TintsOf(Game::SoldierSide::Hostile));

    Assert::IsTrue(hostile.size() == data.parts.size());
    std::size_t recolored = 0;
    for (std::size_t part = 0; part < data.parts.size(); ++part)
    {
      const Game::MaterialTint* const tint = TintNamed(Game::SoldierSide::Hostile, NameOfPart(soldier, part));
      if (tint != nullptr)
      {
        ++recolored;
        Assert::IsTrue(SameColor(hostile[part].diffuse, tint->diffuse));
        Assert::IsTrue(SameColor(hostile[part].emissive, tint->emissive));
      }
      else
      {
        Assert::IsTrue(SameColor(hostile[part].diffuse, data.parts[part].material.diffuse));
        Assert::IsTrue(SameColor(hostile[part].emissive, data.parts[part].material.emissive));
      }
      // The highlight is the model's own either way.
      Assert::IsTrue(SameColor(hostile[part].specular, data.parts[part].material.specular));
      Assert::AreEqual(data.parts[part].material.specularPower, hostile[part].specularPower, 0.0f);
    }
    Assert::IsTrue(recolored >= 3);
  }

  TEST_METHOD(TheRifleWearsItsSidesLight)
  {
    const Neuron::CmoMesh& rifle = TestRig().Rifle();
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(rifle, data));
    const std::vector<Neuron::SkinnedMaterial> own = Game::TintedMaterials(rifle, data.parts, Game::TintsOf(Game::SoldierSide::Own));
    const std::vector<Neuron::SkinnedMaterial> hostile =
      Game::TintedMaterials(rifle, data.parts, Game::TintsOf(Game::SoldierSide::Hostile));

    bool found = false;
    for (std::size_t part = 0; part < data.parts.size(); ++part)
    {
      if (NameOfPart(rifle, part) == L"Glow")
      {
        found = true;
        Assert::IsFalse(SameColor(own[part].emissive, hostile[part].emissive));
      }
    }
    Assert::IsTrue(found);
  }

  TEST_METHOD(PartsThatAreNotTheMeshesOwnComeBackUntouched)
  {
    const Neuron::CmoMesh& soldier = TestRig().Soldier();
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(soldier, data));
    data.parts.pop_back();
    const std::vector<Neuron::SkinnedMaterial> materials =
      Game::TintedMaterials(soldier, data.parts, Game::TintsOf(Game::SoldierSide::Hostile));

    Assert::IsTrue(materials.size() == data.parts.size());
    for (std::size_t part = 0; part < data.parts.size(); ++part)
    {
      Assert::IsTrue(SameColor(materials[part].diffuse, data.parts[part].material.diffuse));
    }
  }

  TEST_METHOD(NoTintsLeaveEveryPartAsAuthored)
  {
    const Neuron::CmoMesh& rifle = TestRig().Rifle();
    Neuron::SkinnedMeshData data;
    Assert::IsTrue(Neuron::MakeSkinnedMeshData(rifle, data));
    const std::vector<Neuron::SkinnedMaterial> materials = Game::TintedMaterials(rifle, data.parts, {});
    for (std::size_t part = 0; part < data.parts.size(); ++part)
    {
      Assert::IsTrue(SameColor(materials[part].diffuse, data.parts[part].material.diffuse));
      Assert::IsTrue(SameColor(materials[part].emissive, data.parts[part].material.emissive));
    }
  }
};

} // namespace GameAppTests
