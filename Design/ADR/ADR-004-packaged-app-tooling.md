# ADR-004 — The packaged-application build tooling is admitted under R14

Accepted on 2026-12-21. Decided by the project owner.

## Context

`VectorDawn` is a packaged (MSIX) desktop application written against C++/WinRT. That project type is built with three NuGet packages, and R14 admitted none. ADR-001 requires each exception to be its own decision.

## Decision

Three packages are admitted, as one decision, because the project template brings them together and none is useful without the others:

- `Microsoft.Windows.CppWinRT` generates the C++/WinRT projection headers during the build, into `Generated Files/`.
- `Microsoft.Windows.SDK.BuildTools` supplies the Windows SDK build tools the packaging steps run.
- `Microsoft.Windows.SDK.BuildTools.MSIX` builds the MSIX package from `Package.appxmanifest` and `Assets/`.

They are build tooling. No library or DLL of theirs is linked into or shipped beside the executable.

## What it buys

An application that installs, updates and uninstalls as a package, and WinRT APIs through a header-only standard C++ projection.

## What it costs

- The build needs a NuGet restore before it can run, and CI needs the package feed to be reachable.
- `Generated Files/` appears in the project folder on every build: well over a thousand headers that nobody wrote. It is ignored by git and skipped by every checker (`AGENTS.md` §2).
- The project file imports six `.props` and `.targets` files the checker does not read. It verifies that each belongs to a package listed in `packages.config`, and cannot vouch for what they set.

## What it forecloses

Building `VectorDawn` from the Windows SDK and MSVC alone.
