# ADR-097: Recover orders, and a pack that comes from ahead

Accepted on 2026-12-25. Recover is the second of the two kinds of order the outing was to have ([04-first-outing.md](../04-first-outing.md), section 4), and the only one that was never built. Stefan's other project, which had added the wide land and the islands, stopped, and he answered the question of where Recover should be built with that. How it works in detail, and every number, is *Proposed*: nobody has played it.

## What is decided

- **`OrderKind::Recover`: take the case from a site and carry it into the hub.** Every kit already lays a case out. Nobody holds the site of such an order. The order is done the moment the case is carried inside the hub's radius, and pays there as any order does. Walking in without it does nothing.
- **One key lifts it and puts it down:** E, within 2.5 m of where it lies (`HandleCaseMessage`, protocol 16). The server decides, as it does at the terminal. A case that is put down lies where the player stood, and since [ADR-108](ADR-108-the-case-on-the-back.md) half a meter behind; it is lifted again there.
- **Whoever carries it cannot sprint,** and shoots, dashes and jumps as ever. `MotionState::carries` says so. It travels with the client's own body in every snapshot, because the client predicts how fast it goes, as it does with the modules.
- **The first lift releases a pack of runners, once.** It comes out of a fabricator in the wild, on the side of it the case is on, and goes for the player whether the case is carried or lies somewhere. Its size is the whole budget of a garrison of the order's strength, spent on runners: 4, 6 and 9 for strengths 1 to 3.
- **The fabricator has to stand ahead of the carrier,** or the site gets no Recover order: within 60 m of the straight way from the case to the hub, at least 15% of that way along it, and at least 40 m from the case. On the deployed land that is five of the sites near the hub: pads 2, 4, 5, 7 and 8.
- **Only near the hub.** The offer the board has for that ring is a Recover and a Clear in turn, the Recover first, where a site for it is free.
- **Dying fails it,** as with any order, and so do the fifteen minutes. The case is then back at its site for the next time. No further order is offered from the field: there is a case to bring home.
- **The cases are drawn as copies that move** (ADR-078) and no longer as part of what stands still, so that the one that was lifted is not also at its site. It is drawn on the back of whoever carries it ([ADR-108](ADR-108-the-case-on-the-back.md), which waits for Stefan's approval of the look), and before the chest where there is no model of the soldier.

## Why

- **From ahead, because that is what was measured.** In Stefan's runs of 2026-12-23 no runner ever struck him, so the chase was the part to prove first. A stand-in for the player walked the case home on the deployed land from each of the near sites, twelve times for each size of pack, against the runners of difficulty 2. A pack that came from behind or from the side was shot on the way: with up to 10 runners it landed 0.6 blows a run at most. A pack that came from a fabricator ahead landed this many blows a run:

| From | Way home | Pack of 4 | Pack of 6 | Pack of 8 |
|---|---|---|---|---|
| Pad 2 | 168 m | 0.3 | 1.2 | 1.8 |
| Pad 4 | 199 m | 0.1 | 0.4 | 0.6 |
| Pad 5 | 301 m | 3.0 | 7.9, died once of 12 | died every time |
| Pad 7 | 357 m | 0.9 | 1.1 | died 4 times of 12 |
| Pad 8 | 341 m | 0.3 | 0.6 | 1.4 |

- **The design's own budget and no new number.** 4, 6 and 9 lie in the range where the table goes from harmless to deadly, and which site it is matters more than one runner more or less.
- **No garrison at the site.** The way back is the fight (section 4). Riflemen who follow the carrier home would make it the Clear order with a case in it.
- **The pack goes for the player and not for the case.** A case that could be put down to call the pack off would be the answer every time.

## Checked, and not

*Checked* with g++ 13 in the cloud: every test of `GameCommonTests` (136), `GameLogicTests` (201) and `GameAppTests` (356). Among them: a carrier who walks home without fighting is reached by the pack, the pack is released once, the order is done only with the case in the hub, and a client is told that its body carries.

*Measured* as above with a stand-in that turns to the nearest runner within 25 m after two thirds of a second, misses by up to 0.06 radians, and dashes away from three blows in four. It is crude in one way that counts: at arm's length it never misses, which a person does. One that never dashes mostly died against 8 where the fabricator stands on the way. On the deployed land a player who stands still at the case of pad 2 is struck 8.4 seconds after lifting it.

*Not checked:* the game. Nobody has carried a case, and none of it was drawn on a GPU: the prompt, the case before the chest, the marks.

## Left open

- **The other near sites never get a Recover order,** for want of a fabricator ahead. A fabricator placed for each in Blender would change that without code.
- **How hard it is depends on the site** more than on the strength, as the table shows. Pad 5 is the hard one.
- **No clip for carrying.** With ADR-108 none is needed: a latch on the back holds the case and the hands stay on the rifle.
- **The cases that no order is out for throw no shadow.** What moves in copies is not in the shadow maps. The case of the order that is out does, with ADR-108.
- **No sound** for the lift, the alarm or the pack.
- **The pack is gone the moment the order ends,** at the hub's edge, as a garrison is.
- **Other players** would see no case: it is told to its own player only.
