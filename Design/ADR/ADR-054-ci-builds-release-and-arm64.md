# ADR-054 — CI builds Release, and ARM64 in Release

**Withdrawn on 2026-12-23 by [ADR-064](ADR-064-ci-builds-debug-x64-only-again.md).** What follows is what was decided and measured, kept for the record.

Accepted on 2026-12-23, with the workflow that implements it. It is phase 1 of [the open world](../06-open-world.md), section 6, which Stefan asked to have built. Amends `AGENTS.md` §3 and §6, and the cost that [ADR-003](ADR-003-arm64-platform.md) recorded: "a platform CI does not build".

## Context

CI built Debug|x64 and nothing else ([ADR-042](ADR-042-ci-runs-side-by-side.md)). Release and ARM64 were held in shape by `Build/CheckProjectFiles.py`, which compares the settings of the project files and compiles nothing.

The open world changes what that is worth. Every budget in its section 5 is a frame time in Release, and the machine that sets the floor is a Snapdragon X, which is ARM64. The renderer's groundwork, the tiles and the collision are written against both from here on, and an error that only the optimizer or only the ARM64 compiler reports would otherwise be found by whoever next builds for that machine by hand.

## Decision

- **Three builds, each a job of its own:** Debug|x64, Release|x64 and Release|ARM64. None waits for another, and all three report when one fails.
- **The tests run in Debug and in Release on x64.** A test that holds a time holds the same limit in both; Release is the faster one.
- **Release|ARM64 is compiled and linked on an x64 machine and not run.** It shows that the code builds for ARM64. It shows nothing about how it behaves there.
- **Debug|ARM64 is not built.** The static check holds its settings to the other three.
- **clang-tidy reads the tree as Debug|x64,** as before.

## What it forecloses

- Claiming from a green CI that the game runs on ARM64. That takes a run on such a machine.

## What it costs

- **Two more Windows machines for each run.** In the first run of this workflow, on a tree of 169 `.cpp` files, the jobs took from start to end: Debug|x64 218 s, Release|x64 249 s and Release|ARM64 249 s, by the times GitHub keeps for each job. They ran at the same time, so the run was done about 30 s later than Debug|x64 alone would have been. It is one run, on machines of unknown speed.
- **Three more jobs that can wait in GitHub's queue,** which ADR-042 measured at more than 30 s for 59 of 208 Windows jobs.

## What it leaves open

- **Running the tests on ARM64.** GitHub has ARM64 Windows machines; whether the toolset and the packages restore on them has not been tried.
- **Whether the simulation gives the same result on both platforms,** which ADR-003 left open and a compile cannot answer.
