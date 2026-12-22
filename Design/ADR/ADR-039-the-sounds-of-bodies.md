# ADR-039 — Feet, a dash and a runner's blow are heard off the bodies as they are drawn

Accepted on 2026-12-22, with the code that implements it. It builds on [ADR-038](ADR-038-sound-files-and-their-table.md).

## Context

`Footstep1`–`4` and `Dash` were made and not played, and the runner ([ADR-031](ADR-031-body-kinds-and-the-runner.md)) had no sound at all: its blow was silent until it landed. Nothing on the wire says that a foot came down, and a snapshot only says that a body is dashing or how far a runner is into its wind-up.

## Decision

**The sounds are read off the bodies, a frame at a time.** `Game::BodySounds` is given everyone that is drawn, the player's own soldier among them, and remembers each from the frame before. This is the pattern of [ADR-029](ADR-029-bolts-that-can-be-heard.md): what is heard is where the picture is. Nothing is added to the protocol.

- **A foot lands for every stride a body covers on the ground**: 1.5 m for a soldier, 1.1 m for a runner. Not during a dash, not while the body rises or falls faster than it goes forward, and not when it moved more than 3 m in a frame, which is a body that was put somewhere.
- **A dash is heard once, when a body starts to dash.**
- **A runner drawing back for its blow is heard once, when its wind-up leaves zero.** This is the warning that lets a player dash away, so it carries to 70 m and has the priority of a shield breaking: it keeps its voice in a busy fight.
- **The blow itself is heard where it is struck**, from the `Fired` event of the strike, which was silent before. A blow that lands is still also the hit it is.
- **The player's own feet and dash are flat and quiet**; everyone else's have their place. A fallen body makes none of these sounds, and a body seen for the first time makes none in that frame.

**The runner has sounds of its own**, made by `Design/Art/Sound/tools/build.py`: `RunnerStep1`–`3`, `RunnerWindUp`, `RunnerStrike`. The wind-up is the same rasp five times, rising, with the fourth left out: a print that repeats itself and drops a copy, as the sound style has it for misprints.

Five uses join `sounds.json`: `Footstep`, `Dash`, `RunnerStep`, `RunnerWindUp`, `RunnerStrike`. None has a sound made in code; without its file it is not heard.

## What this forecloses, and what it costs

- **Feet follow distance, not the animation.** A foot is heard every 1.5 m whatever the clip shows. Tying them to the clip's foot contacts is better and needs the animator to say when a foot is down.
- **"In the air" is a guess** from how fast a body rises. A foot can be heard at the top of a jump.
- **Each body in sight costs a look a frame**, and each running body about four short sounds a second at the lowest priority, so they are the first to lose a voice.
- **The wind-up sound is half a second and the wind-up itself is 0.3 to 0.6 seconds** by difficulty. At the hardest the blow lands before the sound has ended.

## What was verified, and what was not

- When a foot lands, a dash and a wind-up are heard, for whom, from where and how loud: 13 tests in `GameAppTests`. The strike's cue: 1 test changed.
- The five new files are read by the WAV reader, and the test of the shipped table checks that they are there. Running `build.py` again left the 24 older files byte for byte as they were.
- **Nothing here has been heard**, the new sounds least of all: whoever made them cannot hear them.
