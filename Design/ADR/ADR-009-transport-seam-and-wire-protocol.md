# ADR-009 — The transport seam and the MVP's wire protocol

Accepted on 2026-12-21, with the code that implements it.

## Context

[ADR-002](ADR-002-project-layout.md) requires the client to reach the in-process server through the transport a remote one would use, and [ADR-005](ADR-005-msquic.md) makes that transport MsQuic while leaving the wire protocol to an ADR of its own. [The MVP](../03-mvp.md), section 4, proposes datagrams for movement and state, a stream for what must arrive, and a latency dial at the seam.

## Decision

### The seam

- **`Neuron::Transport` is one end of a connection to one peer.** It sends and receives whole messages, each either a `Datagram` (may be lost or reordered) or `Reliable` (arrives, in order). It is polled: `Send` never blocks and `Receive` hands out what has arrived. Game code on either side sees this type and nothing of what is behind it.
- **A datagram is at most `MAX_DATAGRAM_BYTES`, 1100 bytes.** QUIC guarantees room for about 1200 on any path; the difference is margin for its framing, not a measured figure.
- **`Neuron::LoopbackTransport` joins two ends inside the process**, for tests.
- **`Neuron::DelayedTransport` is the latency dial.** It wraps any transport and adds delay, jitter and datagram loss in each direction. It takes time from its caller and its choices from a seeded xorshift32, so a test replays the same network on every run and every compiler.

### The protocol

- **Every message starts with one byte that names its kind**, and its fields follow at fixed sizes, little-endian. Both platforms the tree builds for ([ADR-003](ADR-003-arm64-platform.md)) are little-endian, so values are copied as they lie in memory.
- **Reliable: `Hello`, `Welcome`, `Events`.** The client says hello with the protocol version; the server answers with the soldier that is the client's. Combat events must not be lost, because a missed kill or shield break cannot be recovered from a later snapshot.
- **Datagram: `Input` and `Snapshot`, each sent every tick.** A lost one is replaced by the next, and waiting for a resend would be worse than the loss.
- **An `Input` repeats the last four ticks of input**, so that three datagrams in a row have to be lost before the server misses a tick.
- **Input is quantized, and the client predicts with the quantized value**: movement axes to 1/127, yaw to 1/65536 of a turn, pitch to 1/32767 of a quarter turn. `Game::Quantized` is the one place that rounding is defined.
- **Each input frame carries the moment of the fight the client was looking at**, since protocol version 2 ([ADR-015](ADR-015-game-server-and-rewind.md)).
- **A `Snapshot` carries the receiving client's own body exactly and everyone else compactly**: 21 bytes a soldier, at most 40 of them. The exact part is what prediction is corrected against.
- **Decoding refuses anything that is not exactly one valid message**: cut short, too long, an unknown enumerator, a count over its limit, or a float that is not finite.

## What it forecloses

- A big-endian platform, without byte-swapping in `ByteWriter` and `ByteReader`.
- More than 40 other soldiers in view of one client, without splitting a snapshot across datagrams or sending deltas.
- Mixing protocol versions. The version is checked at hello and nothing negotiates. *Since [ADR-063](ADR-063-a-client-says-which-world-it-holds.md) the client is told that the versions differ.*

## What it leaves open

- Delta compression, and sending only what a client can see. *Since [ADR-059](ADR-059-snapshots-of-what-changed.md), protocol version 11, a snapshot is what changed in rounded values, and carries up to 255 soldiers.* The line-of-sight filter waits for the arena.
- How many soldiers and how many bytes a second the real path carries. Nothing has been measured.
