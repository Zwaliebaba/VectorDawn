# ADR-006 — WinPixEventRuntime is admitted for PIX markers

Accepted on 2026-12-21. Decided by the project owner.

## Context

PIX on Windows shows a frame as a timeline of named events when the program emits them. The functions that emit them are in `WinPixEventRuntime`, which is a NuGet package and not part of the Windows SDK, so R14 excluded it.

## Decision

`WinPixEventRuntime` is admitted, under the MIT licence, for CPU and GPU event markers.

`pix3.h` turns the markers on when `USE_PIX` is defined, and defines it itself in a build with `_DEBUG`. A Release build does not define `USE_PIX`, and there the marker macros compile to nothing.

## What it buys

Readable PIX captures of a Direct3D 12 frame.

## What it costs

The package's `.targets` file links the import library and puts `WinPixEventRuntime.dll` in the output in every configuration, Release included, whether or not any marker is compiled in.

## What it leaves open

Whether Release should carry the DLL at all. Keeping it out means making the import conditional on the configuration, which the project file does not do today.
