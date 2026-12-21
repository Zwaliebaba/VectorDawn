# ADR-010 — How MsQuic is wrapped

Accepted on 2026-12-21, with the code that implements it.

## Context

[ADR-005](ADR-005-msquic.md) admits MsQuic and leaves open which library wraps it. [ADR-009](ADR-009-transport-seam-and-wire-protocol.md) defines `Neuron::Transport`, the seam the wrapper has to fill.

## Decision

- **The wrapper is engine code, split by who needs it.** `NeuronCore` holds `QuicApi` (the library and its registration) and `QuicConnection` (a `Transport`, and the code that connects out). `NeuronServer` holds `QuicListener` and the development certificate. The connecting side lives in `NeuronCore` and not in `NeuronClient` so that `NeuronServerTests` can run a real client against a real listener without a sideways edge between the two halves of the engine.
- **`<msquic.h>` and `<windows.h>` stay out of every public header.** The wrapper's classes hold their state behind a pointer, and one header, `QuicInternal.h`, defines that state for the QUIC sources alone. Game code sees `Transport`.
- **Each project that compiles or links against MsQuic lists the package**: `NeuronCore` and `NeuronServer` for the header, `NeuronServerTests` and `VectorDawn` for the import library and the DLL beside the binary.
- **One connection carries both kinds of delivery.** Datagrams are QUIC datagrams. Reliable messages share one bidirectional stream, opened by the connecting side, each prefixed with its length as four little-endian bytes. A length over one megabyte closes the connection.
- **MsQuic's threads stop at the wrapper.** Callbacks put what arrives in a queue under a lock, and the game takes it out with `Receive` on its own thread. Nothing of the game runs on a MsQuic thread.
- **Handles are closed where MsQuic allows it.** A stream closes itself in its own shutdown-complete callback. A connection's destructor asks for shutdown, waits for the shutdown-complete callback, and only then closes the handle and frees what the callbacks used.
- **`WindowsHeaders.h` in `NeuronCore` is the one owner of the Windows macro family** that AGENTS.md §4 asks for.

## What it forecloses

- A second stream, without changing both ends: the server allows its peer exactly one.
- Destroying a connection from inside one of its own callbacks. The destructor waits for a callback, and would wait for itself.

## What it leaves open

- Throughput, latency and the cost of the copy at the queue. Nothing has been measured.
- Reconnection. A connection that closes stays closed, and whoever owns it makes another.
