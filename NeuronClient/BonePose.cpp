#include "pch.h"

#include "BonePose.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Neuron
{

namespace
{

[[nodiscard]] BoneTransform SampleTrack(const std::vector<CmoKey>& _track, float _seconds) noexcept
{
  const auto after = std::ranges::upper_bound(_track, _seconds, {}, &CmoKey::seconds);
  if (after == _track.begin())
  {
    return after->transform;
  }
  const CmoKey& before = *(after - 1);
  if (after == _track.end())
  {
    return before.transform;
  }
  const float spanSeconds = after->seconds - before.seconds;
  const float amount = spanSeconds > 0.0f ? (_seconds - before.seconds) / spanSeconds : 0.0f;
  return Blend(before.transform, after->transform, amount);
}

} // namespace

void BindPose(const CmoMesh& _mesh, BonePose& _outPose)
{
  _outPose.resize(_mesh.bones.size());
  for (std::size_t bone = 0; bone < _mesh.bones.size(); ++bone)
  {
    _outPose[bone] = _mesh.bones[bone].local;
  }
}

void SampleClip(const CmoMesh& _mesh, const CmoClip& _clip, float _seconds, bool _loop, BonePose& _outPose)
{
  const float lengthSeconds = _clip.endSeconds - _clip.startSeconds;
  float seconds = std::clamp(_seconds, _clip.startSeconds, _clip.endSeconds);
  if (_loop && lengthSeconds > 0.0f && std::isfinite(_seconds))
  {
    seconds = std::fmod(_seconds - _clip.startSeconds, lengthSeconds);
    if (seconds < 0.0f)
    {
      seconds += lengthSeconds;
    }
    seconds += _clip.startSeconds;
  }

  _outPose.resize(_mesh.bones.size());
  for (std::size_t bone = 0; bone < _mesh.bones.size(); ++bone)
  {
    const bool keyed = bone < _clip.tracks.size() && !_clip.tracks[bone].empty();
    _outPose[bone] = keyed ? SampleTrack(_clip.tracks[bone], seconds) : _mesh.bones[bone].local;
  }
}

void BlendPoses(const BonePose& _from, const BonePose& _to, float _amount, BonePose& _outPose)
{
  const std::size_t boneCount = std::min(_from.size(), _to.size());
  _outPose.resize(boneCount);
  for (std::size_t bone = 0; bone < boneCount; ++bone)
  {
    _outPose[bone] = Blend(_from[bone], _to[bone], _amount);
  }
}

void ComputeBoneMatrices(const CmoMesh& _mesh, const BonePose& _pose, std::vector<DirectX::XMFLOAT4X4>& _outBoneToModel)
{
  _outBoneToModel.assign(_mesh.bones.size(), IDENTITY_MATRIX);
  for (const std::uint32_t bone : _mesh.boneOrder)
  {
    if (bone >= _pose.size())
    {
      continue;
    }
    const DirectX::XMMATRIX toParent = ToMatrix(_pose[bone]);
    const std::int32_t parent = _mesh.bones[bone].parent;
    DirectX::XMStoreFloat4x4(
      &_outBoneToModel[bone],
      parent < 0 ? toParent
                 : DirectX::XMMatrixMultiply(toParent, DirectX::XMLoadFloat4x4(&_outBoneToModel[static_cast<std::size_t>(parent)])));
  }
}

void XM_CALLCONV ComputeSkinPalette(const CmoMesh& _mesh, const std::vector<DirectX::XMFLOAT4X4>& _boneToModel,
                                    DirectX::FXMMATRIX _modelToWorld, std::vector<DirectX::XMFLOAT4X4>& _outPalette)
{
  const std::size_t boneCount = std::min(_mesh.bones.size(), _boneToModel.size());
  _outPalette.resize(boneCount);
  for (std::size_t bone = 0; bone < boneCount; ++bone)
  {
    const DirectX::XMMATRIX bindToModel =
      DirectX::XMMatrixMultiply(DirectX::XMLoadFloat4x4(&_mesh.bones[bone].inverseBind), DirectX::XMLoadFloat4x4(&_boneToModel[bone]));
    DirectX::XMStoreFloat4x4(&_outPalette[bone], DirectX::XMMatrixMultiply(bindToModel, _modelToWorld));
  }
}

} // namespace Neuron
