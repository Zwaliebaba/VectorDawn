# Blocky soldier + rifle (.cmo)

| File | Contents |
|---|---|
| `soldier.cmo` | 1 skinned mesh, 10056 vertices, 5296 triangles, 6 materials, 20 bones, 4 clips |
| `rifle.cmo` | 1 static mesh, 4368 vertices, 2356 triangles, 4 materials, no skeleton |
| `CmoReader.h` | Header-only C++17 reader: parsing, clip sampling, skin palette, handedness conversion |
| `preview.png` | Studio views rendered directly from the two files with `tools/preview.py` |
| `tools/` | Python generator (`build.py`, `rig.py`, `cmo_io.py`, `render.py`, `preview.py`) and the C++ test (`test_reader.cpp`) |

## Conventions

- Right-handed, +Y up, metres. The soldier faces +Z, stands on y = 0 and is 1.838 m tall. His left is +X.
- Front faces are counter-clockwise. With right-handed view/projection matrices set `FrontCounterClockwise = TRUE`.
- For a left-handed engine call `cmo::ConvertHandedness(mesh, cmo::MirrorAxis::X)` on both files after loading.
  The data is then left-handed with clockwise front faces (D3D default rasteriser state) and the soldier still faces +Z.
  `MirrorAxis::Z` is the conventional flip; the soldier then faces -Z.
- Matrices are `XMFLOAT4X4` as stored by Visual Studio: row-major, row-vector (`v' = v * M`, translation in `_41.._43`).
- Texture-free materials use Diffuse, Specular, SpecularPower and Emissive. Vertex colour is white.
  The amber visor and optic have low emission. Reserve the brighter lime Glow for faction lights.
- The helmet, breastplate, collar, pack, cuffs and leg plates use chamfered sections over the skinned body.
  A 32 degree crease keeps large planes distinct. Interpolate the normals per pixel for the visor reflections.
- The preview uses a warm key, cool fill, shadows, a simulated horizon reflection, tone mapping and 2x supersampling.
  These lighting effects belong to the preview and must be supplied by the game renderer at runtime.
- Skinning: at most two influences per vertex, weights sum to 1. Blends sit at the waist, neck, elbows, wrists,
  knees and ankles (696 of 10056 vertices); everything else has weight 1.0 on `boneIndex[0]`. Unused slots are index 0, weight 0.
  Plain linear blend skinning is assumed, so elbows and knees thin slightly at deep bends.
- `MeshExtents` describes the bind pose. At all 129 authored key times across four clips, soldier plus rifle stay inside
  x -0.47..0.43, y 0..1.85, z -0.85..1.00, so use those as culling bounds.

## Skeleton

All bind-pose bone orientations are identity (model axes) except the two sockets, so `LocalTransform` is a pure
translation for every other bone. Parents always precede children.

| # | Bone | Parent | Bind position (x, y, z) |
|---|---|---|---|
| 0 | Root | - | 0, 0, 0 |
| 1 | Hips | Root | 0, 0.95, 0 |
| 2 | Spine | Hips | 0, 1.08, 0 |
| 3 | Chest | Spine | 0, 1.25, 0 |
| 4 | Neck | Chest | 0, 1.50, 0 |
| 5 | Head | Neck | 0, 1.56, 0 |
| 6 / 9 | L_UpperArm / R_UpperArm | Chest | ±0.27, 1.44, 0 |
| 7 / 10 | L_LowerArm / R_LowerArm | upper arm | ±0.27, 1.14, 0 |
| 8 / 11 | L_Hand / R_Hand | lower arm | ±0.27, 0.86, 0 |
| 12 / 15 | L_UpperLeg / R_UpperLeg | Hips | ±0.11, 0.92, 0 |
| 13 / 16 | L_LowerLeg / R_LowerLeg | upper leg | ±0.11, 0.52, 0 |
| 14 / 17 | L_Foot / R_Foot | lower leg | ±0.11, 0.10, 0 |
| 18 | R_HandSocket | R_Hand | -0.27, 0.80, 0 |
| 19 | L_HandSocket | L_Hand | 0.27, 0.80, 0 |

Hinge axes in bind pose: elbows and knees bend about local X (knee flexion positive, elbow flexion negative).

## Attaching the rifle

Rifle space: origin at the centre of the pistol grip, +Z towards the muzzle, +Y up.
`R_HandSocket` is the rifle's frame expressed in the soldier's skeleton, so:

```cpp
int socket = cmo::FindBone(soldier, L"R_HandSocket");
XMMATRIX rifleWorld = XMLoadFloat4x4((XMFLOAT4X4*)&global[socket]) * soldierWorld;
```

Points in rifle space: support-hand grip (0, 0, 0.27), muzzle tip (0, 0.10, 0.56), butt (0, 0.085, -0.31).
In all four clips the left hand is solved onto the support-hand grip, so the rifle needs no second attachment.

## Clips

| Clip | Length | Keys | Notes |
|---|---|---|---|
| Idle | 3.0 s | 46 per bone (15 Hz) | Low ready, breathing, slow head turn |
| Walk | 1.0 s | 31 per bone (30 Hz) | One full cycle (two steps), low ready |
| Run | 0.6667 s | 21 per bone (30 Hz) | One full cycle, rifle at port arms, short flight phase |
| Aim | 2.0 s | 31 per bone (15 Hz) | Shouldered hold with slight sway; blend into it from Idle |

- Every clip loops: the last key equals the first.
- Locomotion is in place. Root stays at the origin; move the character in code
  (start from about 1.3 m/s for Walk and 3 m/s for Run and tune against foot slide).
- Every bone has a key at every sample time. Keys are ordered by time, then bone index.
- `Keyframe.Transform` is the bone's local (bone -> parent) matrix. Only Hips has animated translation.

## File layout (little-endian, packed)

```
uint32 meshCount
per mesh:
  wstr   name
  uint32 materialCount
  per material:
    wstr   name
    132 B  Material   { float4 Ambient, Diffuse, Specular; float SpecularPower; float4 Emissive; float4x4 UVTransform }
    wstr   pixelShaderName
    wstr   texture[8]
  uint8  hasSkeleton
  uint32 subMeshCount
    20 B   SubMesh    { uint32 MaterialIndex, IndexBufferIndex, VertexBufferIndex, StartIndex, PrimCount }
  uint32 indexBufferCount
    uint32 indexCount, uint16 indices[]
  uint32 vertexBufferCount
    uint32 vertexCount
    52 B   Vertex     { float3 position; float3 normal; float4 tangent; uint32 colorRGBA; float2 uv }
  uint32 skinningBufferCount          (0, or equal to vertexBufferCount)
    uint32 vertexCount
    32 B   SkinningVertex { uint32 boneIndex[4]; float boneWeight[4] }
  40 B   MeshExtents  { float3 center; float radius; float3 min; float3 max }
  if hasSkeleton:
    uint32 boneCount
      wstr   name
      196 B  Bone     { int32 ParentIndex; float4x4 InvBindPos, BindPos, LocalTransform }
    uint32 clipCount
      wstr   name
      float  startTime, endTime
      uint32 keyCount
      72 B   Keyframe { uint32 BoneIndex; float Time; float4x4 Transform }

wstr = uint32 count of UTF-16LE code units including the terminating zero, then the units. count 0 = empty, no data.
```

## D3D12 notes

- Index format `R16_UINT`, triangle list.
- Slot 0 (52 B): `POSITION R32G32B32_FLOAT @0`, `NORMAL R32G32B32_FLOAT @12`, `TANGENT R32G32B32A32_FLOAT @24`,
  `COLOR R8G8B8A8_UNORM @40`, `TEXCOORD R32G32_FLOAT @44`.
- Slot 1 (32 B, soldier only): `BLENDINDICES R32G32B32A32_UINT @0`, `BLENDWEIGHT R32G32B32A32_FLOAT @16`.
- Vertex shader: `pos = mul(float4(in.pos, 1), palette[in.idx.x]) * in.w.x + ...` with
  `palette[i] = InvBindPos[i] * global[i]` (`cmo::ComputeSkinPalette`). Transpose on upload if your HLSL uses column-major packing.
- One draw per submesh: 6 for the soldier, 4 for the rifle.

## What was and was not checked

- The C++ test loaded both models, checked bind pose skinning (maximum error 2.4e-7), loop closure,
  X and Z mirroring, winding and rejection of four truncated inputs. The Python reader consumed both files
  to the last byte. All vertex normals face out relative to their triangles. The support socket and foregrip
  differ by less than 0.001 mm at every authored key time.
- Not checked: the files were never loaded in a D3D12 renderer or by DirectXTK. The layout was written against
  `ModelLoadCMO.cpp` / `CMO.h` from DirectXTK12, but `pixelShaderName` ("Phong.dgsl") is a guess at what Visual Studio writes.
- The model is a hand-built approximation of one front view. The back, the backpack and the rifle details are invented.
- The rifle uses an open stock, a separate support grip and a faceted barrel. Its attachment frame and muzzle position are unchanged.

## Regenerating

```
cd tools
python3 build.py ..            # rewrites ../soldier.cmo and ../rifle.cmo (needs numpy)
python3 preview.py ..          # regenerates ../preview.png (needs numpy and Pillow)
g++ -std=c++17 -O2 test_reader.cpp -o test_reader && ./test_reader ..
```

Proportions, colours, bone positions and the four pose functions are all in `rig.py`.
