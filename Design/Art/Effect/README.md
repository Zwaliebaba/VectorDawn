# Effect textures (.dds)

Five textures for the lights of the fight. The game reads its copy in `VectorDawn/Assets/Effects` at start
([ADR-027](../../ADR/ADR-027-effect-textures.md)): `Game::LoadEffectTextures` loads them as the layers of the effect
pipeline's one texture, in the order of `Game::EffectTexture`, which is the order of this table. If one is missing or they
stop being one size and format, the fight is drawn without textures.

| File | What it is | Where it goes |
|---|---|---|
| `glow.dds` | A soft round light | A bolt's halo, the bloom at the start of a dash, a glow behind any other effect |
| `flash_front.dds` | A muzzle flash seen down the barrel: a hot middle and seven uneven tongues | A sheet across the muzzle |
| `flash_side.dds` | A muzzle flash seen from the side. The muzzle is the middle of the left edge and the flame goes right | Two crossed sheets along the barrel |
| `sparks.dds` | Thin streaks with bright heads thrown from a point | A hit on plating, a shot ending on ground or cover |
| `shield_ripple.dds` | A ring, brightest at its outer edge, showing hexagonal cells | A hit on a shield, scaled up as it spreads |
| `preview.png` | Each texture added to sky and to ground in the colors of both sides, from the compressed texels | |
| `tools/build.py` | The generator. `python Design/Art/Effect/tools/build.py --preview` rewrites everything here | |

## Style

They follow the concept art ([`EnvironmentConcept01.png`](../EnvironmentConcept01.png)): hard planes that glow. The two
flashes and the sparks are cut from flat-sided shards with sharp edges, not from smoke, and only `glow.dds` and the faint
bloom behind a flash are soft, as the bloom around the art's light strips is. The shield's cells echo the hologram over the
plaza. The preview tints them as the game does: the player's lime green, the red of the towers on the far hill, the
hologram's cyan for a shield and the ground lamps' amber for sparks.

## Format

- 256 by 256, **BC4_UNORM** (`DXGI_FORMAT` 80), one channel, with all nine mips down to one texel. 43,852 bytes a file.
- The file has the DX10 header: `DDS `, the 124-byte header with the FourCC `DX10`, then the 20-byte extension that names the format by its DXGI number. A reader that only knows the old FourCCs will not open it.
- **The channel is how much light there is, from 0 to 1, in linear light.** It is not a color and not sRGB. The color comes from the vertex: `light.rgb * texel`, and `cover * texel`, so one texture serves the player's green and everyone else's red.
- Every texture is dark at its rim, except `flash_side.dds` at its left edge, where the muzzle is. Sample with clamped addressing.
- Linear filtering with mips. The streaks in `sparks.dds` are a texel or two wide and go soft a few mips down; that is what distance does to sparks anyway.

## How they were made

In code, from a fixed seed, by `tools/build.py`: no photograph, no painted source and nothing under a licence. The generator
draws each texture at four times the size and averages it down, builds the mips by averaging, and encodes BC4 itself. It then
decodes its own output and reports the worst difference from what it meant to store: 2 of 255 for the glow and up to 18 of 255
at the thin edges of the sparks, which is what eight values to a block of sixteen texels can say.

It needs numpy, and Pillow for the preview. Neither is part of the game (AGENTS.md R14).

## What was and was not checked

The bytes were written by this script and read back by this script's own decoder, and the game's reader
(`Neuron::ParseDds`) accepts all five, which a test holds. They have not been opened by a GPU or by `texconv`, and what a
shader samples from them has not been looked at.
