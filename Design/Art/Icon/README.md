# Application icon and splash screen

A slate V with the sun rising between its arms: the first letter of Vector, and the Dawn. The owner chose it on 2026-12-22 over a half-printed cube and the headquarters tower. It is the game's own mark and belongs to no faction, so it uses neither [emblem](../Style/README.md).

![Splash screen](../../../VectorDawn/Assets/SplashScreen.scale-200.png)

| File | What it is |
|---|---|
| `Icon.svg` | The icon above 50 pixels |
| `IconSmall.svg` | The same at 50 pixels and under: a thicker V and fewer, larger facets |
| `Splash.svg` | The splash screen, 1240 by 600. It fades into `#141D26`, and all of its border is that color |
| `make_icons.py` | Draws all of it and writes the images in `VectorDawn/Assets` |

Change the picture in `make_icons.py` and run it again; never edit a `.png` or `.svg` by hand. It needs `pip install cairosvg`.

The lettering is our own, drawn from straight strokes and 45° cuts. It has only the letters of the name, and no font license comes with it.
