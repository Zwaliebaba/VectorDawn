# ADR-005 — MsQuic is the network transport

Accepted on 2026-12-21. Decided by the project owner.

## Context

The client and the server talk over a network ([design foundation](../00-foundation.md), section 3), and aimed combat needs a transport with both reliable and unreliable delivery. R14 admitted no third-party code, which left writing one by hand on UDP.

## Decision

`Microsoft.Native.Quic.MsQuic.Schannel` is admitted: Microsoft's implementation of QUIC, under the MIT licence, in the variant that uses the operating system's TLS stack (Schannel) and so brings no second cryptography library with it. The package ships `msquic.dll` for x64 and ARM64, and the DLL is copied beside the executable by the build. The application also lists the architecture-specific DLL as an MSIX packaging output, so deployment includes it beside the executable. When updating the NuGet package, update that output path alongside the package imports.

## What it buys

Encrypted, congestion-controlled streams and datagrams without writing and securing a transport protocol.

## What it costs

- A DLL that ships with the game and must be kept current for security fixes.
- The transport's behaviour under load is the library's, not ours. No figure is quoted here because none has been measured.

## What it forecloses

A hand-written transport, unless a later ADR replaces this one.

## What it leaves open

Which library wraps it. `AGENTS.md` §2 keeps the engine ignorant of the game, so the wrapper belongs in the engine layer; where exactly is decided when it is written. The wire protocol on top of it is its own ADR.
