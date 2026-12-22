#pragma once

#include <DirectXMath.h>

#include "BoneTransform.h"
#include "CmoModel.h"

#include <vector>

namespace Neuron
{

/// Where every bone of a skeleton is in its parent, in the order of the mesh's bones.
using BonePose = std::vector<BoneTransform>;

/// The pose the mesh was made in.
void BindPose(const CmoMesh& _mesh, BonePose& _outPose);

/// The pose of a clip at a moment. A looping clip wraps around its length, in either direction, and any
/// other holds its first or last key outside it. A bone the clip leaves alone keeps the pose the mesh
/// was made in.
void SampleClip(const CmoMesh& _mesh, const CmoClip& _clip, float _seconds, bool _loop, BonePose& _outPose);

/// Part of the way from one pose to another, bone by bone. `_amount` runs from 0 to 1, and the poses are of one skeleton.
void BlendPoses(const BonePose& _from, const BonePose& _to, float _amount, BonePose& _outPose);

/// Every bone's matrix from the bone to the model, from a pose of that mesh.
void ComputeBoneMatrices(const CmoMesh& _mesh, const BonePose& _pose, std::vector<DirectX::XMFLOAT4X4>& _outBoneToModel);

/// What the vertex shader blends by: for every bone, the matrix that takes a vertex from where the mesh
/// was made to where the pose puts it, and then through `_modelToWorld`.
void XM_CALLCONV ComputeSkinPalette(const CmoMesh& _mesh, const std::vector<DirectX::XMFLOAT4X4>& _boneToModel,
                                    DirectX::FXMMATRIX _modelToWorld, std::vector<DirectX::XMFLOAT4X4>& _outPalette);

} // namespace Neuron
