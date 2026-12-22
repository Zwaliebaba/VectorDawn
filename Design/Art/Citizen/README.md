# Citizens (.cmo)

People who walk around the city so that it looks lived in. They carry nothing, do nothing to the player and belong to no
faction. The brief is [section 13 of the art brief](../ArtBrief.md). None has been seen in the game yet.

| File | Outfit | Hair | Triangles |
|---|---|---|---|
| `CitizenManCoat.cmo` | Knee-length coat | Short | 1,894 |
| `CitizenManWorker.cmo` | Jacket with a yoke, work trousers, boots | Short, with a beard | 2,168 |
| `CitizenManTunic.cmo` | Belted tunic | Bald on top | 1,870 |
| `CitizenManVest.cmo` | Vest over a short-sleeved shirt | Swept | 1,780 |
| `CitizenWomanCoat.cmo` | Belted coat with a wide hem, boots | Bun | 2,102 |
| `CitizenWomanDress.cmo` | Belted dress with short sleeves | Bob | 1,902 |
| `CitizenWomanWorker.cmo` | Jacket with a yoke, trousers, boots | Ponytail | 2,020 |
| `CitizenWomanShawl.cmo` | Tunic with a shawl | Headscarf | 1,862 |
| `preview.png` | All of them, the clips, eight other colorings, and the soldier for scale | | |

![The citizens](preview.png)

## Conventions

Those of [the soldier](../Model/README.md): meters, right-handed, +Y up, facing +Z, standing on y = 0, mirrored in X at load. The bones
are the soldier's first 18, with the same names, order and parents, at the places of a smaller body. The two hand sockets are
left out, because nobody carries anything. The men are 1.8 m tall and the women 1.7 m; the soldier is 1.84 m.

The two bodies have the same bones but not the same bone lengths, so a clip's bone offsets belong to its own body. **Play the clips
of a file on that file.** All eight have the same three.

| Clip | Length | Made for | Keys | Notes |
|---|---|---|---|---|
| Idle | 8.0 s, loops | Standing | 121 per bone, 15 Hz | Weight on the left leg, a look to the left, then the same on the right |
| Walk | 1.0 s, loops | 1.3 m/s, 1.30 m per cycle | 61 per bone, 60 Hz | The left foot lands at 0 s, on its heel |
| Run | 0.65 s, loops | 3.6 m/s, 2.34 m per cycle | 40 per bone, 60 Hz | The left foot lands at 0 s |

All movement is in place and Root never moves. For culling use x and z -0.55..0.55 and y 0..1.80.

## Making a crowd of eight models

The six materials are places that take a color, and carry the outfit's own when the game gives none: `Cloth`, `ClothSecond`,
`Trousers`, `Skin`, `Hair`, and the soldier's `Black` for shoes and eyes. `Game::TintedMaterials` already swaps colors by such names.
There is no `Glow`: light means something in this game, and a citizen has nothing to say with it.

| For | Colors, sRGB |
|---|---|
| `Cloth`, `ClothSecond`, `Trousers` | Stone `#8F8C87`, sand `#A88F73`, clay `#8C6352`, chalk `#C9C4BA`, dusk `#5E6975`, ink `#2B3340`, umber `#4C3B30`, ash `#66696E` |
| `Skin` | `#E0B091`, `#C28C69`, `#8C5E42`, `#573829` |
| `Hair` | `#171312`, `#40281A`, `#85633D`, `#9E9C96` |

- **Never dress them in green, red, violet, cyan or amber.** Those are the signal colors, and green and red are what the soldiers wear.
- Scale the whole figure by 0.95 to 1.05. Divide the walking speed by the same number to get the clip's speed.
- Start each citizen at another point of the clip, and vary the walking speed between 1.1 and 1.5 m/s.

## What the game needs to show them

- **Loading.** The files are not in `VectorDawn/Assets` yet. `Assets/Models` may hold them without a change to the checker; each file also
  has to be listed in `VectorDawn.vcxproj` and its `.filters`.
- **Drawing.** `SkinnedPipeline` draws them as they are, and each citizen is one draw. It makes at most 128 draws a frame, and a soldier with a
  rifle takes two, so a crowd shares that number with the fight.
- **Clips.** The soldier's animator, `Game::SoldierAnimator`, expects the soldier's clips and hand sockets, so a citizen needs a simpler player:
  one looping clip, and a blend of about 0.2 s between Idle and Walk.
- **Being shot at.** A citizen stops shots and is not hurt (*Decided*). The server therefore holds each one's place and tests shots against
  the two blocks of [the brief](../ArtBrief.md), and the client shows them where the server says. If the game scales a figure, the
  server has to scale its blocks by the same number. There is no clip for being hit.
- **Moving.** Paths, avoiding each other and turning are code, and there is none yet.

## Regenerating

`python citizens.py ../../Citizen` in [`../Model/tools`](../Model/tools), with numpy and Pillow. It needs no Blender. The script writes all
files and the preview, reads each file back and prints what is off: a foot that slides or cannot reach the ground, a sole below the ground,
arms outside the 0.70 m that a soldier is hit in, a clip that does not close, or more than 3,000 triangles.

A new outfit is one function that puts parts together, about ten lines, and any hair goes with any outfit of that script.

## What was and was not checked

All eight pass the script's checks. `CmoReader.h` loads and mirrors them, their faces wind the same way as the soldier's, and every clip
closes. They were looked at in the software preview only, not in the game. In Run a raised knee lifts the hem of a coat or dress stiffly, like a board.
