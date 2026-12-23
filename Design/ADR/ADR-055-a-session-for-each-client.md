# ADR-055 — The server holds a session for each client

Accepted on 2026-12-23, with the code that implements it. It is the first step of the server for many players ([the open world](../06-open-world.md), section 4 and decision 10). Stefan asked on 2026-12-23 that the server stays in the client's executable for now.

## Context

`Game::GameServer` served one client ([ADR-015](ADR-015-game-server-and-rewind.md)): one connection, one player, one queue of inputs, one board. `Game::ServerHost` took the first connection its listener was offered and ignored the rest ([ADR-017](ADR-017-server-host-and-aim.md)). Both records name a second client as the thing they foreclose. The open world asks for one process that holds one world for 50 to 200 players.

## Decision

- **A session is a connection and what belongs to it.** `GameServer` keeps a list of sessions. Each holds its transport, its player's soldier, its waiting inputs, the last input tick played, and the board last sent. What ADR-015 says about inputs, prediction and rewind holds for each session by itself.
- **The server owns the connections.** `Attach` takes the transport and keeps it until `IsOpen` says it has gone. A caller that kept the transport could let go of it between the server's look and its own, and the server would talk to nothing. `ServerHost` hands over every connection its listener has, each step.
- **One step takes in every session, steps the fight once, and tells every session.** The fight is one `Simulation`, and all players are bodies in it. A snapshot goes to each session with its own body exact and the rest roughly, as before. Every session is still sent every event and up to 40 other bodies, whoever is nearest or not: who is told of what is the next step, and not this one.
- **Nothing moves while nobody plays**, as before. The fight starts with the first hello and stops when the last player has gone.
- **A player that leaves takes its bodies along.** `Simulation::Remove` takes a body out for good. The session's player goes, and with it every body that was stood up to fight that player. A bolt in flight flies on.
- **A body's number is used again only when its body has gone.** Numbers are 16 bits on the wire. With bodies coming and going a long run comes round to the start, so `Spawn` passes over a number that is standing, and gives zero when all 65,535 are.
- **At most 250 sessions** (`MAX_SESSIONS`), the population target with room over it. One more is turned away: `Attach` lets go of its connection. The number is not measured; it is there so that the count has a bound at all.
- **Players arrive around the start and not on it.** A player's body gives way to nobody ([ADR-035](ADR-035-bodies-give-way.md)), so two on one spot would stay there. The first stands on the start, and each next one on the nearest free spot of a sunflower's pattern around it, 1.5 m apart.

### What each player's fight is about: *Decided on 2026-12-23*

How orders work for several players was a question of the game's design that nobody had answered when this was built: [the first outing](../04-first-outing.md), section 7, leaves parties and contested orders for later. The server did the least that keeps the game whole for everyone, and Stefan then decided that this is how it is: each player their own, and orders neither shared nor contested.

- **Every player has their own fight.** Each session has an `OrderDirector` of its own: its own board, its own money, its own order and its own garrison. Two players can take orders for the same site, and then two garrisons stand there.
- **A garrison fights its own player.** It can be shot by anyone, since every body is in the one hit test, and a hit wakes it, but it goes for the player it was stood up for.
- **The save file belongs to the first player the server welcomes**, for as long as the server runs ([ADR-042](ADR-042-pay-and-the-save.md)). In the game as it ships that is the one player there is. Whoever comes later starts with nothing and keeps nothing: there are no accounts to keep it under.

## What it forecloses

- A caller that keeps a connection after handing it over. The tests keep the other end of a loopback wire and nothing else.
- Telling a client why it was turned away. A full server closes the connection, and a hello of another protocol version is still met with silence. *Since [ADR-063](ADR-063-a-client-says-which-world-it-holds.md) a client of another version or on other ground is told so; a full server still only closes.*

## What it leaves open

- **Who is told of what.** Every session is sent every event, and the first 40 bodies in the order they were made. With more than 40 bodies in the fight some players do not see the bodies nearest to them. The grid of bodies and the 300 m rule are the next step. *Since [ADR-061](ADR-061-a-grid-of-bodies-and-who-is-told.md) a client is told of the bodies within 300 m, the nearest first.*
- **The cost of many sessions.** A step looks at every pair of bodies to keep them apart, tests every shot against every body, and finds a body by its number by looking through all of them. None of that was timed with more than one player.
- **The ways on foot.** Each player's orders keep a `WayField` of their own, which covers the whole ground. That is memory and time per player that 200 players on a larger island cannot pay.
- **Orders for parties and contested orders**, and a save per player, which needs to know who a player is.
- **A way in for a second player.** The executable still starts its own server and connects to it over localhost. Nothing yet lets it join a server somebody else runs.

## What was and was not checked

- `GameServerTests.cpp`: a second client gets a soldier of its own and each sees the other; each is moved by its own input alone; a client that leaves takes its bodies along and the fight goes on for who stays; nothing moves once everybody has gone; a full server turns the next one away and takes one again when a seat is given up; every player has a board of their own and only the first comes into the saved money. `SimulationTests.cpp`: a removed body is gone and the rest stay; a number is not given twice while its body stands, over more spawns than there are numbers.
- `ServerHostTests.cpp`: two clients over QUIC on localhost are each welcomed and shown each other.
- Not checked: more than two players in the running game, which has no way to join yet, and the step time with many sessions.
