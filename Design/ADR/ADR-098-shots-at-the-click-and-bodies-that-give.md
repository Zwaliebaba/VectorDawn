# ADR-098: Shots at the click, and bodies that give way

Status: accepted, 2026-12-28. The first of the seven steps Stefan chose on that day to make the fight look better. It adds to ADR-017 (what the client predicts), ADR-020 (how a soldier's body moves), ADR-025 (the lights of the fight) and ADR-036 (the runner's body).

## Context

Stefan asked for two things: an enemy that is hit should be knocked back a bit, and the gun should recoil. Both existed and neither was seen. The player's flash, sound and recoil waited for the server's word of the shot, about a sixth of a second after the click on the pretended link. The recoil clip moves the muzzle 10 cm and nothing moved the camera. The hit clip moves a soldier's head 6 cm, which is 2.5 pixels at 25 m on a 1080p screen, the same way wherever the shot came from.

## Decision

1. **The player's own shot is shown in the step that fires it.** `GameClient` counts the ticks between shots as the server does and puts the `Fired` event into `Events` itself. The server's word of that shot is then not handed over again, so flash, sound, recoil and the tally each see it once. A shot the client did not foresee is played when the server tells of it. A shot the server never fired is forgotten after 30 ticks.
2. **What a shot hits is still only the server's to say.** Hit marks, sparks on a body, jolts and damage come with its word, as before.
3. **The player's bolt gives its head start back in flight.** It flies at half its speed until the clock the events arrive on has caught up with it. Beyond about 40 m on the pretended link it lands when the server says what it hit. Nearer than that it stops at the body in its way and the sparks follow. A slug's streak ends on the body in its way, too.
4. **A body that is hit gives way from the hips up,** along the shot, and twists around the side that was struck. The hit that breaks a shield adds to that. The turn goes over whatever the body is doing, takes the rifle with it, and is gone in a fifth of a second. A runner is knocked as a whole over its feet.
5. **It is drawn only.** The feet, the boxes a shot is tested against, and the aim stay where they are, so nothing on the server or in the protocol changes. The jolt is kept near the 10 cm that armor may be off its box: the head goes 8 cm at a hit and 12 cm for an instant when the shield breaks.
6. **Recoil is the clip played 1.6 times beyond itself,** and the shoulders rock back with it. The muzzle goes 21 cm.
7. **The camera is kicked straight back,** 6 cm by the pulse rifle and 3 cm by the autorifle, never more than 10 cm. It goes back along the way it looks, so the crosshair stays on its point.
8. **The kick, the lean and the twist are one spring,** critically damped and stepped exactly (`KickSpring`), so they do the same at every frame rate and do not swing past rest.

## Why

- **No push on the server.** A body that is moved by being hit is harder to hit again, and one that is moved out of cover is a new rule of the fight. That would be decided by play, not by looks.
- **No climbing aim.** Recoil that lifts the crosshair changes how the weapon is used. This does not.
- **Half speed, and not the bolt at full speed.** At full speed a bolt would reach a target at 25 m about 170 ms before its sparks. At half speed that is about 60 ms.

## Checked, and not

*Checked* with g++ 13 in the cloud: all 371 tests of `GameAppTests`. The client and the real `GameServer` were also run against each other for 9000 ticks, 50 ms each way, with the weapon changed and the trigger let go at random: 1279 shots shown ahead, 1279 fired by the server, none played twice, all from the same place and the same way. With 5% of the datagrams lost and 30 ms of jitter the count is the same, and the worst shot was shown 18 cm and half a degree off.

*Measured* from the models: the figures in 5 and 6. At a recoil the left hand slides 1.3 cm on the rifle.

*Not checked:* the game. None of it was seen on a screen, and `WinMain.cpp` was not compiled in the cloud. Every size is a first guess to be tuned by eye.

## Left open

- **A hit nearer than 40 m** has its sparks a few hundredths of a second after the bolt stops.
- **At the moment of death** a player may see one shot the server did not fire.
