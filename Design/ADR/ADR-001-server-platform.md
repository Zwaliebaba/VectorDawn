# ADR-001 — The server is built on the client's platform and toolchain

Accepted on 2026-12-21. Decided by the project owner.

## Context

Vector:Dawn has a server as well as a client: one authoritative process per world ([design foundation](../00-foundation.md), section 3). `AGENTS.md` was written for a Direct3D 12 game. It names x64 Windows as the only platform (§3) and allows the executable to be built from the Windows SDK and the MSVC standard library and nothing else (R14). It did not say whether either rule covers the server.

A server for this game needs persistence, and true-aim combat under full loot needs anti-cheat. Those are the two places where a third-party dependency is most likely to be argued for.

Three alternatives were considered: a Windows server held inside R14 with no exceptions ever, a Linux server, and leaving the question open until the first server code.

## Decision

The server is a Windows x64 program built from this tree, with the same toolset, compiler settings and rules as the client. Code that has to behave the same on both sides, such as movement and hit resolution, is shared between them rather than written twice.

R14 binds the server as it binds the client. A dependency that proves necessary is an exception to R14, and each exception is its own ADR stating what it buys and what it costs. This ADR grants none.

## What it forecloses

- **Linux hosting.** The server runs on Windows hosts, with whatever that costs in licences and in choice of host. No figure is quoted because none has been measured.
- **A second compiler or build system.** There is one toolchain, and the Windows job in CI covers the server.
- **A commercial anti-cheat product or a third-party database by default.** Either needs its own ADR first.

## What it leaves open

Sharing code does not by itself make the client and the server agree bit for bit. R16 notes that `/arch:AVX2` lets MSVC contract floating-point expressions differently at different optimisation levels, so a Debug client and a Release server can disagree in the last bit. Whether the shared simulation code tolerates that through reconciliation, or becomes a deterministic core under R16's rules, is a later decision with its own ADR.
