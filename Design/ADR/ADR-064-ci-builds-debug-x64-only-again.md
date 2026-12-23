# ADR-064 — CI builds Debug|x64 only, again

Accepted on 2026-12-23. Withdraws [ADR-054](ADR-054-ci-builds-release-and-arm64.md) on the day it was made. `AGENTS.md` §3, §6 and §7, the workflow and the pull request template are as they were before it.

## Context

ADR-054 added Release|x64 and Release|ARM64 to the Windows build, so that a pull request shows an error only the optimizer or only the ARM64 compiler reports. Each took 218 to 249 s on a machine of its own.

Stefan, on seeing the three builds on every pull request: "Is that really needed?" and "please remove both. I am not using the ARM64 that much, mainly the x64 laptop."

## Decision

- **CI builds and tests Debug|x64, and nothing else.** The two Release builds are out of `build.yml`.
- **The project configurations stay.** Release and ARM64 are built by whoever needs them, on their own machine.
- **`Build/CheckProjectFiles.py` stands in for the builds that are not made,** as before ADR-054: it holds the four to one another on every setting that is not about optimisation or the instruction set.
- **What ADR-054 added to the run's report stays** ([ADR-023](ADR-023-measuring-a-run.md)): the build, the adapter, the frame's time and the video memory.

## What it costs

- An error that only the Release or the ARM64 compiler reports is found by whoever next builds that, not by the pull request that made it. The code of the open world is written from a machine without Windows, so its first Release build is Stefan's.
- Nothing in CI runs the tests optimized. A test that only fails there is not seen.

## What follows for measuring

Asked on the same day whether the x64 laptop should then be the machine the performance targets are set for, with the Snapdragon kept as the lower limit the game must still run well on, Stefan agreed. Everyday measurements are made on the x64 laptop from here on. Its budgets are open until a run on it has been measured; the figures in [the open world](../06-open-world.md), section 5, are still the Snapdragon's.
