# Blocky soldier + rifle (.cmo)

| File | Contents |
|---|---|
| `soldier.cmo` | 1 skinned mesh, 8944 vertices, 4696 triangles, 6 materials, 20 bones, 16 clips |
| `rifle.cmo` | 1 static mesh, 4368 vertices, 2356 triangles, 4 materials, no skeleton |
| `rifle_animated.cmo` | Optional skinned version of the same rifle, 2 bones and a synchronized Reload clip |
| `autorifle.cmo` | The autorifle, 1 skinned mesh, 4608 vertices, 2480 triangles, 3 materials, 2 bones and the same Reload clip. See [the autorifle](#the-autorifle) |
| `autorifle_preview.png` | The autorifle alone and in the soldier's hands |
| `CmoReader.h` | Header-only C++17 reader: parsing, clip sampling, skin palette, handedness conversion |
| `SoldierPose.h` | CPU reference for locomotion, sighted upper body, hit reactions and directional falls |
| `runner.cmo` | The runner, a failed print of the soldier: 1 skinned mesh, 5928 vertices, 3124 triangles, 4 materials, 18 bones, 5 clips. See [the runner](#the-runner) |
| `runner_preview.png` | The same views of the runner, by `tools/runner.py` |
| `preview.png` | Studio views rendered directly from the CMOs with `tools/preview.py` |
| `tools/` | Python generator (`build.py`, `rig.py`, `cmo_io.py`, `render.py`, `preview.py`, `runner.py` for the runner and `citizens.py` for [the citizens](../Citizen/README.md)) and C++ tests (`test_reader.cpp`, `CheckSoldierPose.cpp`) |

## Conventions

- Right-handed, +Y up, metres. The soldier faces +Z, stands on y = 0 and is 1.838 m tall. His left is +X.
- Front faces are counter-clockwise. With right-handed view/projection matrices set `FrontCounterClockwise = TRUE`.
- For a left-handed engine call `cmo::ConvertHandedness(mesh, cmo::MirrorAxis::X)` on the soldier and the selected rifle after loading.
  The data is then left-handed with clockwise front faces (D3D default rasteriser state) and the soldier still faces +Z.
  `MirrorAxis::Z` is the conventional flip; the soldier then faces -Z.
- Matrices are `XMFLOAT4X4` as stored by Visual Studio: row-major, row-vector (`v' = v * M`, translation in `_41.._43`).
- Texture-free materials use Diffuse, Specular, SpecularPower and Emissive. Vertex colour is white.
  ArmorGreen and ArmorDark keep the green shell and trim. Visor controls the curved gold faceplate.
  The rifle retains its amber lens. Tint Glow for faction ownership.
- The helmet, breastplate, collar, pack, cuffs and leg plates use chamfered sections over the skinned body.
  A 32 degree crease keeps large planes distinct. Interpolate the normals per pixel for the visor reflections.
- The preview uses a warm key, cool fill, shadows, a simulated horizon reflection, tone mapping and 2x supersampling.
  These lighting effects belong to the preview and must be supplied by the game renderer at runtime.
- Skinning: at most two influences per vertex, weights sum to 1. Blends sit at the waist, neck, elbows, wrists,
  knees and ankles (696 of 10320 vertices); everything else has weight 1.0 on `boneIndex[0]`. Unused slots are index 0, weight 0.
  Plain linear blend skinning is assumed, so elbows and knees thin slightly at deep bends.
- `MeshExtents` describes the bind pose. For the soldier with rifle across all sixteen raw clips, use padded local culling
  bounds of x -1.70..1.70, y -0.02..1.90, z -1.70..1.76 (sampled at 240 Hz, before mirroring).
  The four falls extend in different directions. For pitched or blended poses update bounds from the posed skeleton.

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
The left hand stays on the support grip except during Reload. Attach the rifle only to the right socket.

### Weapon actions

- `Shoot` starts at the first Aim sample. Trigger one clip per shot. Recoil peaks around 0.029 s and settles
  by 0.10 s. Projectile, sound and muzzle flash events belong to the game and can use the starting frame.
- `Reload` draws the rifle across the chest. The left hand leaves the foregrip at 0.15 s, takes the magazine
  at 0.45 s, moves to the belt, seats it at 1.35 s and returns to the foregrip at 1.69 s.
  The exchange uses one magazine mesh throughout. There is no dropped prop.
- `rifle.cmo` remains static. For magazine movement use `rifle_animated.cmo` in its place, attached to the same socket.
  During Reload sample the weapon's Reload clip with the same elapsed time and playback speed as the soldier.
  For every other action use the weapon bind pose. Apply the weapon skin palette in rifle space before
  applying the socket transform. The complete rifle stays attached to the right hand during the exchange.

```cpp
const auto* weaponClip = layers.sinceReload >= 0.f && layers.sinceReload < 2.f ? cmo::FindClip(weapon, L"Reload") : nullptr;
cmo::SamplePose(weapon, weaponClip, layers.sinceReload, false, weaponLocal);
cmo::ComputeGlobals(weapon, weaponLocal, weaponGlobal);
cmo::ComputeSkinPalette(weapon, weaponGlobal, weaponPalette);
```

### The autorifle

`autorifle.cmo` takes the place of `rifle_animated.cmo` and is attached, mirrored and animated in the same way, with the same grips,
muzzle tip (0, 0.10, 0.56) and butt. Every clip of the soldier fits it. It has no Lens, because it has no optic, and only a
small Glow mark on each side. There is no second file without a skeleton: its bind pose is the whole weapon.

The box magazine hangs to 0.22 m below the origin, 0.14 m lower than that of the pulse rifle. In the last pose of DeathForward its
foot lies up to 11 mm below flat ground, because that clip was set down on the pulse rifle.

## Clips

| Clip | Length | Keys | Notes |
|---|---|---|---|
| Idle | 3.0 s | 46 per bone (15 Hz) | Low ready, breathing, slow head turn |
| Walk | 1.0 s | 121 per bone (120 Hz) | 1.60 m per cycle at 1.6 m/s |
| Run | 0.5 s | 61 per bone (120 Hz) | 2.75 m per cycle at 5.5 m/s |
| Aim | 2.0 s | 31 per bone (15 Hz) | Shouldered hold with slight sway |
| StrafeLeft | 0.4667 s | 57 per bone (120 Hz) | 2.567 m per cycle at 5.5 m/s, left |
| StrafeRight | 0.4667 s | 57 per bone (120 Hz) | 2.567 m per cycle at 5.5 m/s, right |
| HitReaction | 0.10 s | 13 per bone (120 Hz) | Additive upper-body flinch relative to Idle |
| Death | 1.5 s | 91 per bone (60 Hz) | Backward fall |
| Shoot | 0.10 s | 13 per bone (120 Hz) | Upper-body recoil from Aim and back |
| Reload | 2.0 s | 121 per bone (60 Hz) | Exchange the magazine and return to Aim |
| Sprint | 0.4333 s | 53 per bone (120 Hz) | 3.25 m per cycle at 7.5 m/s |
| DeathLeft, DeathRight | 1.3 s each | 79 per bone (60 Hz) | Fall onto the corresponding side |
| DeathForward | 1.4 s | 85 per bone (60 Hz) | Knees first, then forearms |
| RunBackward | 0.4667 s | 57 per bone (120 Hz) | 2.567 m per cycle at 5.5 m/s, backward. The left boot lands at 0 s, as in the other gaits |
| Jump | 0.9 s | 55 per bone (60 Hz) | In place, does not loop, holds the last frame. The game lifts the soldier; the top is at 0.46 s |

The game does not play RunBackward and Jump yet. The build copies the models of this directory to `VectorDawn/Assets/Models`
([ADR-052](../../ADR/ADR-052-models-follow-design-art.md)).

### Moving fire

Construct one `Game::SoldierPose` per instance after mirroring X. Keep the mesh alive and stationary in memory.
The CMOs contain full poses for standalone preview. Use the sampler to combine them before computing globals.
An unlayered travel clip carries the weapon across the body. The sighted layer uses Aim's first sample and
rebases Spine against the moving hips. A hit adds local rotations relative to Idle. The chest compensates
while sighted so the barrel retains the direction of Aim or the active recoil. Both hands and sockets follow.

```cpp
Game::SoldierPose pose(soldier); // construct once
Game::SoldierLayers layers;
layers.aiming = true;
layers.pitchRadians = pitchRadians;
layers.sinceShot = shotAgeSeconds;
layers.sinceHit = hitAgeSeconds;
layers.sinceReload = reloadAgeSeconds;
pose.Sample(L"Run", distanceMeters / 5.5f, layers, local);
cmo::ComputeGlobals(soldier, local, global);
cmo::ComputeSkinPalette(soldier, global, palette);
```

- Accumulate horizontal distance along the active gait. Divide by its authored speed to get base seconds.
  Use the same rule for lateral sprints. At 7.5 m/s the strafe clock advances at 7.5 / 5.5.
  In the source +X is left. After MirrorAxis::X, +X is right and the clip names stay unchanged.
- Action ages are real seconds since each event, negative while inactive. Keep aiming true between shots.
  Restart recoil on Fired. The 100 ms action fits both the three-tick and five-tick intervals at 30 Hz.
  Hit does not reset the shot or locomotion timer. Reload takes precedence over recoil.
- On Killed use `Game::FallClip(right, forward)` with the shot travel direction projected onto the victim's
  game-world right and forward axes. Pass the resulting base name and seconds since death to Sample.
  It overrides all layers and clamps at the final key. Zero horizontal direction falls backward.
- All movement is in place. The root stays fixed. Only Hips translates on the soldier.
  Keep the rifle attached to the right socket and use the same reload age for both models.
- Direct CMO playback uses `Game::IsLoop(name)` for the loop flag. The layer mask and gameplay event times
  live in the sampler and caller. The CMO format stores only the clips.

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
- Slot 1 (32 B, soldier and animated rifle): `BLENDINDICES R32G32B32A32_UINT @0`, `BLENDWEIGHT R32G32B32A32_FLOAT @16`.
- Vertex shader: `pos = mul(float4(in.pos, 1), palette[in.idx.x]) * in.w.x + ...` with
  `palette[i] = InvBindPos[i] * global[i]` (`cmo::ComputeSkinPalette`). Transpose on upload if your HLSL uses column-major packing.
- One draw per submesh: 6 for the soldier, 4 for the rifle.

## What was and was not checked

- The C++ test loaded all three models, checked bind pose skinning (maximum error 2.4e-7), loop closure on the seven looping clips, one-shot clamping,
  X and Z mirroring, winding and rejection of four truncated inputs. The Python reader consumed all three files
  to the last byte. All vertex normals face out relative to their triangles. The support socket and foregrip
  differ by less than 0.001 mm at authored foregrip keys. With the C++ sampler at 240 Hz the maximum distance
  between the magazine grip and left socket during the exchange was 0.45 mm.
- At 240 Hz with and without X mirroring, maximum absolute ankle drift per axis over a contact was
  0.13 mm walking, 1.18 mm running, 1.92 mm sprinting and 0.70 mm strafing. The test also checks
  both fire intervals with overlapping hits, pitch, unchanged leg transforms and four held fall poses.
- Not checked: the files were never loaded in a D3D12 renderer or by DirectXTK. The layout was written against
  `ModelLoadCMO.cpp` / `CMO.h` from DirectXTK12, but `pixelShaderName` ("Phong.dgsl") is a guess at what Visual Studio writes.
- The model is a hand-built approximation of one front view. The back, the backpack and the rifle details are invented.
- The rifle uses an open stock, a separate support grip and a faceted barrel. Its attachment frame and muzzle position are unchanged.

## Regenerating

```
cd tools
python3 build.py ..            # regenerates the rifles (needs numpy)
python3 preview.py ..          # regenerates ../preview.png (needs numpy and Pillow)
g++ -std=c++17 -O2 test_reader.cpp -o test_reader && ./test_reader ..
g++ -std=c++17 -O2 CheckSoldierPose.cpp -o check_pose && ./check_pose ..
```

Proportions, colours, bone positions and the pose functions are all in `rig.py`.

`soldier.cmo` is no longer what `rig.py` makes: its mesh and the stance in Idle and HitReaction were revised in the file on 2026-12-22.
`build.py` therefore leaves it alone. `build.py <directory> --soldier` writes the old soldier, with the old stance.

## The runner

Made by `python tools/runner.py .` from this directory, with numpy and Pillow. It needs no Blender. The script holds the clips
against section 7 of [the art brief](../ArtBrief.md) and prints what differs. The conventions are the soldier's, except where
this says otherwise.

- The bones are the soldier's first 18, with the same names, order and parents. The two hand sockets are left out. The bind
  pose stands upright and no clip shows it: every clip bends the body down onto its hands.
- No material holds a faction's color. `Glow` is the misprint's white in the file, unlike the soldier's, and the game makes it weak and flickering.
- The trunk is a stack of closed slabs that each hang on one bone, so Death can pull them apart. Death therefore moves bones and
  not only turns them. A player that keeps only the rotations shows it wrong.
- Outside Death the trunk and head stay in the solid block of 1.2 x 1.2 x 0.9 m. Hands and feet reach 30 cm outside it at most. The raised
  arm of Strike goes up to 1.23 m. For culling use x -1.45..0.95, y 0..1.25, z -1.15..1.00, before mirroring.

| Clip | Length | Keys at 60 Hz | Notes |
|---|---|---|---|
| Idle | 2.0 s, loops | 121 per bone | Starts crouched. The same jerk comes at 0.6 and at 1.1 s |
| Run | 0.4 s, loops | 25 per bone | 3.4 m per cycle at 8.5 m/s. Left foot down at 0 s, right foot at 0.033, right hand at 0.2, long arm at 0.25 |
| Strike | 1.0 s | 61 per bone | From the first frame of Idle and back to it. Arm highest at 0.27 to 0.3 s, hit at 0.4 s |
| Flinch | 0.15 s | 10 per bone | From the first frame of Run and back to it |
| Death | 1.0 s | 61 per bone | From the first frame of Run. Falls apart to its right and lies still from about 0.95 s |
