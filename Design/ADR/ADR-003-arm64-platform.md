# ADR-003 — ARM64 is a platform alongside x64

Accepted on 2026-12-21. Decided by the project owner. Amends [ADR-001](ADR-001-server-platform.md) and `AGENTS.md` §3, which named x64 as the only platform. Amended by [ADR-041](ADR-041-arm64-instruction-set.md): ARM64 states an instruction set too, and the compiler does have a switch for it.

## Context

`AGENTS.md` §3 allowed x64 and nothing else, and R16 requires `/arch:AVX2` in every project. The first project file carried ARM64 as well as x64. The alternatives were to remove ARM64 and keep the rule, or to keep ARM64 and change it.

## Decision

Every project and the solution carry x64 and ARM64, in Debug and Release. No other platform is allowed; Win32/x86 stays out.

The two platforms differ in exactly one setting. x64 states `/arch:AVX2`. ARM64 states no instruction set, because the compiler has no such switch there. Everything else reads the same on both, and `Build/CheckProjectFiles.py` fails a project where it does not.

The server remains a Windows x64 program, as ADR-001 decided. This ADR adds a platform the tree builds for; it does not move the server.

## What it forecloses

- **Assuming AVX2 in code.** An intrinsic from `<immintrin.h>` no longer compiles everywhere. SIMD goes through `DirectXMath.h`, which has both an SSE/AVX and a NEON implementation, or sits behind a platform check with a second path.
- **Treating one platform's floating-point results as the other's.** R16 already warns that x64 may contract `a*b+c` into an FMA differently at different optimisation levels. Two instruction sets widen that: an x64 and an ARM64 build of the same code are not expected to agree in the last bit.

## What it costs

- **A platform CI does not build.** CI builds Debug|x64 (`AGENTS.md` §6). ARM64 is held in shape by the static check on the project files and by nothing else, so an ARM64 build can break without any gate going red. Whoever relies on ARM64 builds it.
- **Every dependency needs ARM64 binaries.** The packages admitted so far ship them.

## What it leaves open

Whether the shared simulation code must be deterministic across the two platforms. ADR-001 left the same question open across Debug and Release; this makes it wider and does not answer it.
