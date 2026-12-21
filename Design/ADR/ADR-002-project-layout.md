# ADR-002 — Two layers of libraries, one executable, and the tests under `Tests\`

Accepted on 2026-12-21. Decided by the project owner.

## Context

`AGENTS.md` §2 left the layout open until the first project was created, and asked for it to be recorded here when it was. The game has a client and a server ([design foundation](../00-foundation.md), section 3), built from one tree ([ADR-001](ADR-001-server-platform.md)), with code that must behave the same on both sides shared rather than written twice.

## Decision

One solution, `VectorDawn.slnx`, with six static libraries in two layers and one executable.

| Project | Layer | Runs on | Builds on |
|---|---|---|---|
| `NeuronCore` | Game engine | server and client | — |
| `NeuronServer` | Game engine | server | `NeuronCore` |
| `NeuronClient` | Game engine | client | `NeuronCore` |
| `GameCommon` | Game logic | server and client | `NeuronCore` |
| `GameLogic` | Game logic | server | `GameCommon`, `NeuronServer`, `NeuronCore` |
| `GameApp` | Game logic | client | `GameCommon`, `NeuronClient`, `NeuronCore` |
| `VectorDawn` | Executable | client, and for now the server too | all six |

The edges run one way. The game layer builds on the engine layer and never the reverse, and the server and client halves of a layer share what is below them and not each other.

Every library has a native unit test project (the Microsoft C++ unit test framework that ships with Visual Studio) at `Tests/<Library>Tests/`, which builds on its library and nothing else.

`VectorDawn` is the client executable. To begin with it also starts the server in the same process, so that one launch gives a running game.

## What it forecloses

- **A project one level in is no longer the only shape.** A test project sits two levels in, under `Tests/`. The checker and `.clang-tidy`'s `HeaderFilterRegex` were taught the second shape in the same change; a third needs the same.
- **A sideways edge.** `NeuronServer` cannot use `NeuronClient`, nor `GameLogic` use `GameApp`, in either direction. What both need moves down into `NeuronCore` or `GameCommon`.
- **Reaching the in-process server by a function call.** Client code talks to it through the transport, as it would to a remote one. `AGENTS.md` §2 states the rule.

## What it leaves open

- **The server's own executable.** ADR-001 makes the server a program. Until it has a project of its own, the client binary contains the server's logic, which is acceptable for development and not for a release: the design asks for server authority and for never sending a client what it should not see.
- **Namespaces.** R9 asks for one namespace per layer. Which names the two layers take is decided when the first type is written.
