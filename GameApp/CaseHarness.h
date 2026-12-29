#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "Order.h"
#include "SkinnedMeshData.h"
#include "SoldierAnimator.h"
#include "SoldierRig.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

// How a case is carried (ADR-108): on a latch at the upper back, which rides on the chest bone. It is drawn only: the
// server says whether the case is carried, and nothing here changes how the carrier moves, aims or is hit. Every number
// is a first guess, tuned by looking.

// The size of the case's model, handle included, with its origin in the middle of its foot. Its long side lies across the back.
inline constexpr DirectX::XMFLOAT3 CASE_HALF_METERS{0.30f, 0.225f, 0.125f};
// Where the middle of a held case is in the soldier model as it was made, facing +Z.
inline constexpr DirectX::XMFLOAT3 CASE_ON_BACK_METERS{0.0f, 1.40f, -0.455f};
// A carrier who aims steeply up leans back until its legs are behind the case. The latch then runs up its rail by this much,
// from the first lean to the second.
inline constexpr float LATCH_RUN_METERS = 0.35f;
inline constexpr float LATCH_RUNS_FROM_RADIANS = 0.40f;
inline constexpr float LATCH_RUNS_TO_RADIANS = 1.20f;

// From the ground to the latch, and back. The claws are folded whenever the case is not on its way: they open as it leaves,
// and close over the last part of the way up.
inline constexpr float CASE_LIFT_SECONDS = 0.45f;
inline constexpr float CASE_LOWER_SECONDS = 0.30f;
inline constexpr float CLAWS_TURN_SECONDS = 0.12f;
inline constexpr float CLAWS_OPEN_RADIANS = 1.75f;
// A case is lifted from arm's length. One that would come from further than this is on the latch at once.
inline constexpr float CASE_FLIES_AT_MOST_METERS = 6.0f;

/// What a bone of the harness's own mesh is.
enum class HarnessBone : std::uint8_t
{
  Rail,     // fast to the pack on the soldier's back
  Carriage, // runs along the rail with the case
  Claws     // on the carriage, and open around its upper end
};

inline constexpr std::size_t HARNESS_BONE_COUNT = 3;

/// The harness as a mesh for the skinned pipeline, made in code from materials the soldier has. Its vertices are in the
/// soldier model, as it was made. The last part is its lights: see `HARNESS_LIGHT_PART`.
[[nodiscard]] Neuron::SkinnedMeshData MakeCaseHarnessMesh(const SoldierRig& _rig);

/// Which parts the harness has, in the order they are drawn.
inline constexpr std::size_t HARNESS_LIGHT_PART = 2;
inline constexpr std::size_t HARNESS_PART_COUNT = 3;

/// What the harness's parts are drawn with: its lights burn while the latch holds and are out while it does not. `_parts`
/// are those of `MakeCaseHarnessMesh`.
[[nodiscard]] std::vector<Neuron::SkinnedMaterial> HarnessMaterials(std::span<const Neuron::SkinnedPart> _parts, bool _isHeld);

/// How far the latch has run up its rail, for a chest that is turned as `_chestToModel` turns it.
[[nodiscard]] float XM_CALLCONV LatchRunMeters(DirectX::FXMMATRIX _chestToModel) noexcept;

/// Takes the case's model, which stands on its origin, to where the latch holds it in the soldier model.
[[nodiscard]] DirectX::XMMATRIX XM_CALLCONV CaseOnLatch(const SoldierRig& _rig, DirectX::FXMMATRIX _chestToModel) noexcept;

/// The case of a Recover order and the harness of whoever is out for it, over time. It is told each frame what the order
/// board says and gives what to draw: the case where it lies, on the back, or on its short way between the two.
///
/// Only a change of the board that is seen here moves the case: a board that is there from the start, or that comes again,
/// shows the case where it is. The rig is not owned, and has to outlive the harness.
class CaseHarness
{
public:
  explicit CaseHarness(const SoldierRig& _rig) noexcept
    : m_rig(&_rig)
  {
  }

  /// Advance by a frame. `_carrier` is the body of the player whose order it is, stood in the world by `_modelToWorld`, or
  /// null while there is none to draw; the case is then not drawn either.
  void XM_CALLCONV Update(DirectX::FXMMATRIX _modelToWorld, float _deltaSeconds, const OrderBoard& _board, const Arena& _arena,
                          const SoldierAnimator* _carrier) noexcept;

  /// Whether there is a harness and a case to draw: while a Recover order is out.
  [[nodiscard]] bool IsShown() const noexcept
  {
    return m_isShown;
  }
  /// Whether the case is on the latch with the claws closed, which is when the harness is lit.
  [[nodiscard]] bool IsHeld() const noexcept
  {
    return m_state == CaseState::Carried && m_sinceChangeSeconds >= CASE_LIFT_SECONDS;
  }
  /// How far the claws are open, from 0 to 1.
  [[nodiscard]] float Open() const noexcept
  {
    return m_open;
  }

  /// What the skinned pipeline draws the harness with, a matrix for each `HarnessBone`.
  [[nodiscard]] const std::array<DirectX::XMFLOAT4X4, HARNESS_BONE_COUNT>& Palette() const noexcept
  {
    return m_palette;
  }
  /// Takes the case's model to the world.
  [[nodiscard]] const DirectX::XMFLOAT4X4& CaseToWorld() const noexcept
  {
    return m_caseToWorld;
  }

private:
  // The case's foot and how it is turned, in the world.
  struct Place
  {
    DirectX::XMFLOAT3 footMeters{};
    DirectX::XMFLOAT4 rotation{0.0f, 0.0f, 0.0f, 1.0f};
  };

  [[nodiscard]] Place PlaceOnGround(const OrderBoard& _board, const Arena& _arena) const noexcept;
  void XM_CALLCONV Lift(DirectX::FXMVECTOR _feet, const Place& _latch, float _amount) noexcept;
  void Lower(const Place& _ground, float _amount) noexcept;

  const SoldierRig* m_rig;
  std::array<DirectX::XMFLOAT4X4, HARNESS_BONE_COUNT> m_palette{Neuron::IDENTITY_MATRIX, Neuron::IDENTITY_MATRIX, Neuron::IDENTITY_MATRIX};
  DirectX::XMFLOAT4X4 m_caseToWorld = Neuron::IDENTITY_MATRIX;
  Place m_place;                      // where the case was drawn last
  Place m_from;                       // where its way started
  float m_landingYawRadians = 0.0f;   // how it lies when it was put down here
  float m_side = 0.0f;                // which way around the carrier it goes, -1 is by its left, 0 is not chosen yet
  float m_sinceChangeSeconds = 10.0f; // long ago
  float m_open = 0.0f;
  std::uint8_t m_site = 0;
  CaseState m_state = CaseState::None;
  bool m_isShown = false;
};

} // namespace Game
