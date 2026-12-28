# ADR-102: The fight lights what is near it

Status: accepted, 2026-12-28. The fifth of the seven steps toward a better looking fight. It adds to [ADR-025](ADR-025-combat-effects.md), whose lights shone on nothing, and to [ADR-049](ADR-049-halo-and-light-on-the-ground.md), whose lamps do not move.

## Context

A bolt, a muzzle flash and a hit are light, and the ground a meter below them stayed as it was. So they looked like something pasted over the picture.

## Decision

1. **A frame has up to twelve point lights** (`Neuron::PointLight`), part of the constants that every body, wall and piece of ground is lit with. A light has a place, a reach and a color, and throws no shadow.
2. **`Game::CombatEffects::Lights` says which:** bolts in flight, muzzle flashes and hits, the nearest to the eye first, and none beyond 90 meters. A color is that of its effect, so light on the ground says whose shot it was, as the shot does.
3. **Reaches are a few meters:** 4.5 for a bolt, 6 for a flash, 4 for a hit and 7 for a shield that breaks. A light goes out smoothly at its reach. Beside it a face gets about as much as the sun gives, up to three times that for a shield that breaks.
4. **Slugs' tracers, dashes and falling water get and give none.** A tracer is a line that is there for a moment. Water is white and would hardly show it.
5. **Effects move on before the picture begins** and not in the middle of it, because the ground is drawn first and has to know them.

## Why

- **Not deferred, not clustered.** Twelve distances for each pixel is little, and a fight rarely has more lights near the eye. When it does, the ones left out are the furthest.
- **No shadows.** A flash lasts four frames. What gives it away is a wall that is lit from the other side, and the short reach keeps that rare.

## Checked, and not

*Checked* in the cloud: all 375 tests of `GameAppTests` with g++ 13, three of them new. The shaders compile with dxc for 6.7 without warnings, and were run on a software graphics driver with a fight at a relay site, soldiers and shadows included, and looked at with and without these lights.

*Not checked:* the game on a GPU, and the time it takes. How strong the lights should be is a guess from pictures that do not move.
