# ADR-020 — How the soldier is animated

Accepted on 2026-12-21, with the code that implements it.

## Context

[The MVP](../03-mvp.md) section 6 proposes how the soldier's 14 clips are played: legs driven by the ground covered, an upper body that aims, fires and flinches over any gait, and a fall picked by the direction of the killing shot. The model directory ships a reference for it, `SoldierPose.h`, built on the reference reader. A review of it found three gaps. It has no blending, so a change of gait, the rifle coming up, and the start of a fall all jump, and the hips sit lower in every gait than standing, so the jump shows. There is no clip for backing up. And it leaves the choice of clip, the clocks and the events to the caller.

[ADR-019](ADR-019-skinned-meshes.md) is the engine's half: the reader, poses and the pipeline. This is the game's half, in `GameApp`.

## Decision

**The parts**

- **`Game::SoldierRig` is the soldier and the rifle made ready**: both meshes mirrored into the world, and the bones and clips the animation needs found once by name. One rig serves every soldier. A model that lacks one of them is refused when the rig is made, so nothing looks up a name or can fail while a frame is drawn.
- **`Game::SoldierAnimator` is one soldier's body over time.** It is told each frame where the soldier is, where it faces and how it aims, and is told `Fire`, `Hit`, `Kill` and `Revive` when they happen. It gives a pose, the bones' matrices, the palettes for the soldier and for the rifle in its hand, and the muzzle's position.
- **`Game::SoldierCast` keeps an animator for every soldier shown**, fed with what the client already has: `Game::CombatEvent`s once a step and `Game::SoldierView`s once a frame. `Game::SoldierRenderer` draws a cast. It is the only part that touches Direct3D, and it has no logic to test.

**The legs**

- **The gait is picked from the velocity along the soldier's own forward and right**, and the velocity is measured from how far the feet moved since the last frame, smoothed over 80 milliseconds. Nothing has to be sent for it. Feet that move more than three meters in a frame were put there, and are not animated as a run.
- **Standing, walking, running, sprinting, two strafes, and backing up.** The lines between them are at 0.4, 2.5 and 6.5 meters a second, each fuzzy by 0.2 so that a speed on a line does not flicker; sideways wins when more of the speed is across than along.
- **Backing up is the Run clip played backward.** The model has no clip for it. The planted foot then travels forward under a body going backward at the same 5.5 meters a second, which a test checks.
- **The stride follows the ground covered**: one cycle of a clip for every stretch its feet were planted for. The legs never cycle faster than 1.1 times a sprint, so a dash, at three times that speed, does not spin them.
- **Gaits hand the stride to each other.** One number says how far through a stride the legs are, and a change of gait keeps it, so the foot that is down stays down.
- **A change of gait is blended over 0.18 seconds from the pose the legs were in**, eased at both ends. The blend starts from a copy of that pose and not from the clip that made it, so a gait changed in the middle of a blend starts from wherever the blend had got to and nothing special has to be done for it. For that fraction of a second the pose blended from does not stride.

**The upper body**

- **The rifle at the shoulder is a layer over the spine and everything that hangs from it**, taken from the first moment of Aim, or from Shoot or Reload while they play. It comes up and goes down over 0.12 seconds. The hips and legs are the gait's, bit for bit, whatever the upper body does.
- **The spine is set so that the torso faces where it does in the aiming clip, then pitched to the aim**, whatever the moving hips under it are doing. A positive pitch lifts the barrel (ADR-007), and the barrel's slope is the sine of the pitch to within 0.02.
- **The rifle stays up for 1.5 seconds after a shot.** The slower weapon fires every sixth of a second and its recoil lasts a tenth; without the hold the rifle would drop between shots. A caller can also hold it up with `SoldierStance::aiming`.
- **A hit is added, not played.** How far the HitReaction clip has turned the spine, chest, neck and head from rest is added to what those bones are doing. While the rifle is up the chest gives its share back, so the barrel stays on its line while the spine and head show the hit.
- **The rifle hangs from the socket in the right hand**, and its own bones follow the same clock as the soldier's reload, so the magazine travels with the hand that holds it.

**Falling**

- **A soldier falls the way the shot was going**: the shot's direction along the victim's own right and forward picks one of four clips, and a shot with no level direction knocks it backward. The fall takes over the whole body over 0.10 seconds from the pose it was in, holds its last pose, and nothing moves it after.
- **A soldier whose plating is gone falls with or without the event**, and one whose plating is back stands up. A dead soldier that leaves the server's picture lies for four seconds.

## What it forecloses

- Sending animation state. Everything is worked out on the client from positions, angles and events, so two clients may show the same soldier a few frames apart in its stride.
- Hit volumes that follow the pose. The server knows nothing of the pose; [combat and the arena](../02-combat-and-arena.md) proposes six volumes that match the model, and they would have to follow the simulation's state and not this.

## What it leaves open

- **A real backward gait, diagonals, a jump and a dash.** A soldier in the air runs in place. Each is a new clip from the model's tools or a blend of two.
- **Turning on the spot.** The feet turn with the yaw and slide.
- **Who is aiming.** `SoldierView` does not say, so a soldier's rifle is up only around its shots. The pitch therefore shows only then.
- **Falls ignore walls and slope**, as the model's notes say, and end 1.4 to 1.7 meters from where the soldier stood.
- **Reload has nothing to call it**: the simulation has no magazine. The clip is played and tested.
- **The numbers**: every duration and speed above is a first guess, in `SoldierAnimator.h`, to be tuned by looking.

## Measured

On the real models, at 60 frames a second, by a program that drives `SoldierAnimator` (the figures are in the cloud container that built this; the tests hold the bounds):

| From standing to | Hips ride lower by | Most the hips move in one frame |
|---|---|---|
| Run, and Run backward | 80 to 139 mm | 17 mm |
| Sprint | 96 to 165 mm | 19 mm |
| Either strafe | 103 to 151 mm | 21 mm |

Cut from one clip to the next, the whole drop is taken in one frame. The tests allow 35 millimeters a frame and no bone more than about twenty degrees.

## What was and was not checked

43 unit tests in `GameAppTests` run against the real `soldier.cmo` and `rifle_animated.cmo`: mirroring and winding of every triangle, weights, gait choice and hysteresis, planted-foot speed forward and backward, every change of gait and changes in the middle of a blend, the rifle coming up, the hold, recoil, pitch, the flinch with the barrel held, the four falls from two facings, revival, the rifle in the hand and the left hand on its grip, the cast's events and lifetimes. **Nothing here has been seen on a screen.** Whether a blend of 0.18 seconds looks right is a question for the executable.
