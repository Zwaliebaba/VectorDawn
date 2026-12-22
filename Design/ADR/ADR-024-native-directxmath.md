# ADR-024 — Vector math is DirectXMath, used the way the library is written

Accepted on 2026-12-22, with the code that implements it. The owner asked for it in these words: "use DirectXMath completely native, that means XMVECTOR for parameters with XM_CALLCONV as function definition and as much as possible the native functions of DirectXMath. So no more Vec3."

## Context

[ADR-007](ADR-007-world-conventions.md) gave the tree a `Neuron::Vec3` of three floats with its own `Add`, `Dot`, `Cross`, `Length` and `Normalize`, and [ADR-019](ADR-019-skinned-meshes.md) added a `Neuron::Quaternion` with its own `Concatenate`, `Rotate` and `Slerp` beside it. Both were scalar code, standard C++ only, and both duplicated what `DirectXMath.h` already does on every platform the solution builds ([ADR-003](ADR-003-arm64-platform.md)). The renderer converted from one to the other at its edge. `DirectXMath.h` is part of the Windows SDK and is on R14's list already.

## Decision

- **`Neuron::Vec3`, `Neuron::Quaternion` and every helper on them are gone.** Nothing replaces them: there is no project wrapper over DirectXMath, no conversion helper, no operator.
- **A value that is computed with is an `XMVECTOR` or an `XMMATRIX`; a value that is kept is an `XMFLOAT3`, `XMFLOAT4` or `XMFLOAT4X4`.** A field of a struct or class, an element of a container, and anything read from or written to the wire or a file is storage. An `XMVECTOR` or `XMMATRIX` is never a field or an element: it is a local, a parameter or a return value. Crossing over is `XMLoadFloat3` and `XMStoreFloat3` and their kin, written out where it happens.
- **A storage field is always initialized**: `DirectX::XMFLOAT3 feet{};`. The default constructor of `XMFLOAT3` leaves its members unset.
- **A function that takes or returns an `XMVECTOR` or `XMMATRIX` is declared `XM_CALLCONV`** and takes its parameters by the library's aliases: `FXMVECTOR` for the first three vectors, `GXMVECTOR` for the fourth, `HXMVECTOR` for the fifth and sixth, `CXMVECTOR` after that; `FXMMATRIX` for the first matrix, `CXMMATRIX` after it. A constructor cannot be `XM_CALLCONV`, so it takes `FXMVECTOR` for the first three and `CXMVECTOR` after. A result comes back by value.
- **The library's named functions do the work**: `XMVectorAdd`, `XMVectorScale`, `XMVector3Dot`, `XMVector3Cross`, `XMVector3Normalize`, `XMVectorLerp`, `XMVectorClamp`, `XMQuaternionMultiply`, `XMQuaternionSlerp`, `XMVector3Rotate`, `XMMatrixMultiply`, `XMMatrixAffineTransformation` and the rest. The overloaded operators are not used: clang does not have them, and the lint runs on clang.
- **Constants are the library's**: `XMVECTORF32` for a constant vector, `g_XMIdentityR0`..`R3`, `g_XMOne`, `g_XMZero`, `XM_PI`, `XM_2PI`, `XM_PIDIV2`.
- **A single angle stays on `<cmath>`.** `std::sin`, `std::cos` and `std::atan2` of one `float` are not vector math, and `XMScalarSin` is an approximation that would change every heading for nothing. Vectors, quaternions and matrices are DirectXMath's.
- **Logic that branches on one component reads that component**, with `XMVectorGetX` or after an `XMStoreFloat3`. A comparison is not forced into a mask where a plain `if` says it.
- **A source or test file that uses the library more than a few times says `using namespace DirectX;` once** and writes the names bare, which the owner asked for on the day this was accepted because a page of `DirectX::` reads badly. R10 is widened for it. A header still writes `DirectX::` out: a directive there would reach every file that includes it.

The conventions that the old helpers carried are now these, and the tests hold them:

| Was | Is |
|---|---|
| `Concatenate(first, then)` | `XMQuaternionMultiply(first, then)` |
| `Rotate(rotation, vector)` | `XMVector3Rotate(vector, rotation)` |
| A turn about up by `yaw` | `XMQuaternionRotationNormal(g_XMIdentityR1, yaw)` |
| A look up by `pitch` | `XMQuaternionRotationNormal(g_XMIdentityR0, -pitch)` |
| A bone's matrix | `XMMatrixAffineTransformation(scale, g_XMZero, rotation, translation)` |

**The wire does not change.** A position was three floats and is three floats, so the protocol stays at version 4, and a `.cmo` file is read as before.

## What changed in behavior

- **Results differ in their last bits.** DirectXMath on `/arch:AVX2` uses FMA and four-wide operations where the old code did scalar arithmetic. No deterministic core is declared (R16, ADR-007), the server's answer wins, and the test that holds the client's prediction equal to the server's step bit for bit still passes, because both call the same compiled `Game::StepMotion`. An x64 client against an ARM64 server may differ in the last bit and be corrected, as before.
- **A vector too short to have a direction.** The old `Normalize` returned zero below a length of a millionth; `XMVector3Normalize` returns zero only at exactly zero and at infinity returns NaN. Code that divides by a length it has not checked checks it first, as it did.
- **A quaternion of no length** was turned into the identity by the old `NormalizeRotation`. Nothing does that now: rotations come from the library's own functions or from `FromMatrix`, which refuses a matrix that is not finite. The test for it is removed with the helper.

## What it forecloses

- **Code that compiles without the Windows SDK's math header.** The simulation was standard C++ only; it now needs `DirectXMath.h`. The header is portable and MIT-licensed, so a Linux server remains possible, but that would make it a dependency R14 has to admit by its own ADR on that platform.
- **`constexpr` vector math.** `SoldierShape.h`'s offsets were `constexpr` functions and are now `XMVECTORF32` constants and inline functions.
- **A math type of our own.** A unit-carrying position type, or fixed-point positions for a deterministic core, would be a new ADR that replaces this one in the code it covers.

## What it leaves open

- **`XMFLOAT3A` and aligned storage.** Nothing is hot enough to have been measured. Storage is the unaligned types until a profile says otherwise.
- **Batching.** `XMVector3TransformCoordStream` and its kin over arrays of soldiers are available and unused.

## Measured

The five suites that do not need Windows were run against the conversion before Windows CI, with g++ 13 on Linux: 264 tests pass with AVX2 and FMA, with DirectXMath's scalar path (`_XM_NO_INTRINSICS_`), and with SSE2 at `-O2`. One trap for anyone who repeats that: GCC at `-O2` miscompiles DirectXMath's SSE2 `XMLoadFloat3` unless given `-fno-strict-aliasing`. MSVC is not affected.
