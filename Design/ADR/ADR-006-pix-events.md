# ADR-006 — WinPixEventRuntime is admitted for PIX markers

Accepted on 2026-12-21. Decided by the project owner. Amended on 2026-12-22, by the project owner: the runtime is kept out of Release.

## Context

PIX on Windows shows a frame as a timeline of named events when the program emits them. The functions that emit them are in `WinPixEventRuntime`, which is a NuGet package and not part of the Windows SDK, so R14 excluded it.

## Decision

`WinPixEventRuntime` is admitted, under the MIT licence, for CPU and GPU event markers.

`pix3.h` turns the markers on when `USE_PIX` is defined, and defines it itself in a build with `_DEBUG`. A Release build does not define `USE_PIX`, and there the marker macros compile to nothing.

**The runtime belongs to Debug and to a Profile configuration, and not to Release.** `VectorDawn.vcxproj` imports the package's `.targets` file under a condition on the configuration, so a Release build neither links the import library nor carries `WinPixEventRuntime.dll`.

Profile is an optimized build that defines `USE_PIX`: Release's settings with the markers on, for captures that measure what ships. It does not exist yet. No marker is emitted anywhere in the tree today, and a third configuration touches every project file, the solution, `AGENTS.md` §3 and the checker that holds the configurations to each other. It is added in the change that emits the first marker, with the import's condition widened to name it.

## What it buys

Readable PIX captures of a Direct3D 12 frame.

## What it costs

The package's `.targets` file links the import library and puts `WinPixEventRuntime.dll` in the output of every configuration that imports it, whether or not any marker is compiled in. That is why the import is conditional.

A source that includes `pix3.h` does not compile in Release unless the include is guarded, because the package's include directory comes with the import. Whoever writes the first marker puts the include and the macros behind one header that is empty without `USE_PIX`.

## What it leaves open

When Profile is added; see above. Until then PIX markers can be captured from a Debug build only.
