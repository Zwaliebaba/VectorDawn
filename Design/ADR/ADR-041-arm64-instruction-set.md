# ADR-041 — ARM64 is compiled for Armv8.7

Accepted on 2026-12-22. Decided by the project owner, who set it in every project file that day and kept it when asked. Amends [ADR-003](ADR-003-arm64-platform.md) and `AGENTS.md` §3 and R16.

## Context

ADR-003 had ARM64 state no instruction set "because the compiler has no such switch there". That was wrong. MSVC takes [`/arch:armv8.0` to `/arch:armv8.9` and `/arch:armv9.0` to `/arch:armv9.4`](https://learn.microsoft.com/en-us/cpp/build/reference/arch-arm64) for ARM64, and compiles for Armv8.0 when nothing is stated. So the rule that the instruction set is stated and not inherited (R16) was not kept on ARM64: the build inherited a default.

## Decision

Every project states `CPUExtensionRequirementsARMv87` for ARM64, in Debug and Release. It is MSBuild's name for `/arch:armv8.7`. x64 keeps `/arch:AVX2`. The instruction set stays the one setting the two platforms differ in, and `Build/CheckProjectFiles.py` fails a project that states another one or none.

## What it buys

The compiler may use what Armv8.1 to Armv8.7 added. The one Microsoft's page names is the atomic instructions of Armv8.1, for the `Interlocked` functions. Nothing has been measured in this game.

## What it costs

- **A floor under the CPU.** Armv8.7 is what the Oryon cores of the Snapdragon X have. Windows on Arm machines from before it, such as those with a Snapdragon 8cx (Surface Pro X, Surface Pro 9 with SQ3), are older than that and can't run the game: they meet an illegal instruction, not a message. Lowering the floor is one value in each project, the checker and this record.
- **It is unproven by CI.** CI builds Debug|x64 (ADR-003). The checker reads that the setting is there; it does not compile with it.
