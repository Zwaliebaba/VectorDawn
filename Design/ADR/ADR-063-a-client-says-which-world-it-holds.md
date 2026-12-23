# ADR-063 — A client says which world it holds, and one that holds another is told so and not let in

Accepted on 2026-12-23, with the code that implements it. It is the fourth step of the server for many players ([the open world](../06-open-world.md), section 4: "a client whose pack hash differs is refused at the welcome"), after [ADR-055](ADR-055-a-session-for-each-client.md), [ADR-061](ADR-061-a-grid-of-bodies-and-who-is-told.md) and [ADR-059](ADR-059-snapshots-of-what-changed.md).

## Context

A client predicts its own body on its own copy of the ground, and the server decides on the server's copy. On different copies the two disagree at every step where the copies differ, and nothing says why: the player is pulled back, or stands in a wall the other end does not have. Today both ends are handed the same `Arena` in one process and cannot differ. With a second player on another machine they can, by an old download or an export from Blender that only one of them has. A server also met a client of another protocol version with silence.

## Decision

- **`Game::WorldHash` is one 64-bit number for the files a world is read from** (`GameCommon/WorldHash.h`): FNV-1a over each file's length and bytes, in a fixed order. It is written here, in thirty lines, and brings no library.
- **An `Arena` carries the hash of its files.** `LoadLandscapeArena` hashes `Landscape.ground` and `Landscape.places` as they lie on the disk and gives the arena the number; an arena that was made, as the tests make them, has the hash of nothing. The server and the client each read it from the arena they were handed, so nothing is passed beside it and `WinMain` did not change.
- **The files are hashed, not what was made of them.** Heights and places become floats through arithmetic that an x64 and an ARM64 build may round differently by the last bit; the bytes of a file are the same everywhere.
- **Only the files the fight reads go in.** Ground that is drawn and not walked on, as the wide ground beyond the land will be, is not part of it: two players with different far land play the same fight.
- **The hello carries it**, after the version: ten bytes. A server refuses a hello whose version or whose hash is not its own.
- **A refusal is a message**, `Refused`, sent reliably instead of the welcome: the reason, `OtherVersion` or `OtherWorld`, and the server's protocol version. The client keeps it (`GameClient::Refusal`) and never plays.
- **A refused session is not heard again.** It keeps its place until the client closes the connection, and a client that wants in comes again. The server does not close the connection itself: a message sent just before a close may not arrive.
- **Two things on the wire never change from here on**: the first two bytes of a hello, its kind and its version, and the three bytes of a refusal. A hello of another version is read as far as its version, and a refusal from a server of another version is read as `OtherVersion` whatever else it holds. Without that, two versions could not tell each other that they differ.
- **Protocol version 13**, as it reached main.

## What it forecloses

- Playing on land that differs from the server's in any byte of those two files, also where the difference would not have mattered: a blank at the end of a line of the places is other land.
- Changing the first two bytes of a hello or the form of a refusal.

## What it leaves open

- **This is a guard against a mistake and not against a cheat.** The client says the number itself, and a changed client says the server's. What stops a cheat is that the server decides every hit and every step on its own copy, which it does.
- **Showing the refusal to the player.** `GameClient::Refusal` is there and nothing draws it: in one executable it cannot happen. The window that lets a player join another machine's server is where it gets its words.
- **The tables in the code are not in the hash**: the kits that stand on a pad, the weapons, the tuning. Two programs of the same protocol version are taken to hold the same tables, which holds for as long as the version is raised with them.
- **Packs.** The open world plans one build that makes world packs with one hash. When it exists its number takes the place of this one, and `Arena::Hash` is where it arrives.
- **The files are read twice at the start**, once to be parsed and once to be hashed. At 6 km by 6 km that is some tens of megabytes read once more, and it goes away with packs that are read as one.

## What was and was not checked

- `WorldHashTests.cpp`: the same bytes give the same number and one byte more or other gives another; a known number worked out apart from the code; two files are not one that holds both, and their order counts; files on disk are hashed as their bytes, and a missing one gives no hash.
- `GroundFileTests.cpp`: land that is read carries the hash of its two files, and a pad moved by a meter is other land.
- `ProtocolTests.cpp`: a hello carries the hash; a hello of another version is read as far as its version, whatever follows; a refusal round-trips, and one from another version says so.
- `GameServerTests.cpp`: a client of another version is told why; a client on other ground is told why, gets no body, and is not heard again, while one with the same files is let in beside it.
- `GameClientTests.cpp`: the client says its arena's hash, keeps the reason it was refused, and sends nothing after.
- Not checked: two machines. Both ends are in one process in everything that runs today, so the refusal has only been seen in tests.
