# ADR-046 — The ground is gray and brown rock, and a site glows in the color of who holds it

Accepted on 2026-12-22, with the code that implements it. The project owner looked at the game beside the [mood board](../Art/Style/MoodBoard.jpg) that day and wrote: "I like the mood board more to be honest." This is the first of the steps that bring the world closer to it. The color values are this change's own, picked from pictures, and are his to change.

## Context

The ground still had the MVP's placeholder colors, olive in the hollows and yellow on the crests. The board has rock: gray in the distance, and dusty brown on the hills where the enemy stands. Every building glowed the Canon's green, because the models are made in it, and the enemy's towers carried the Canon's emblem. The board shows the enemy as red on the skyline, and [the style guide](../Art/Style/README.md) has decided that ownership is a color.

## Decision

- **The ground is colored by how steep it is.** A triangle flatter than 7 degrees is cool gray, `#8F8C88`, which is the rock of the far land around it. One steeper than 28 degrees is dusty brown, `#A18A7C`, and between the two the colors run over into each other. Sites and the ground between them are level, so people are seen on gray and the ridges behind them are brown.
- **The brown is grayer than the guide's `#A9826C`.** Under the game's sun that one came out orange. `Game::MakeGroundVertices` holds both colors.
- **The brown fades over the last 40 meters before the field's edge**, because the far land that begins there is one gray and the two would meet in a line.
- **`Game::SitePlacement` says who holds a piece**: the Canon, the Apocrypha or nobody. `PlaceKit` is told the holder and hangs that side's emblem on the tower, `EmblemBroken` for the Apocrypha. The hub is the Canon's. Every site is the Apocrypha's, because an order is to clear it. A fabricator in the wild is nobody's.
- **`Game::MakeSiteVertices` draws the material named `Glow` in the holder's color**: as it was made for the Canon, `#FF1F14` for the Apocrypha, which is the red of its soldiers' lights, and a weak white for nobody, which is the misprints'. Amber lamps and the terminal's screen are not `Glow` and stay as they are.
- **The rules of the fight do not read the holder.** It is on the shared type because the layouts of the sites are, and both emblems stop nothing.

## What it leaves open

- **A site that changes hands.** The brief has a tower turn green when its site is cleared. Holders are set when the land is laid out, and the triangles are baked once.
- **The fabricator's flicker.** Its light is weak and steady; the runner's flickers.
- **Paving on the pads and ways**, which the brief proposes. The board's outposts stand on bare rock.
- **The light.** The sun, the sky and the shade are the MVP's, and the board owes much of its look to them. That is the next step.
- **The orange of the boxes** stays: it is what a building without its model is drawn in, so that a missing file shows.

## What was and was not checked

Checked in the cloud, with g++ 13 against a stand-in for the test framework: the new and changed tests of `GameCommonTests` and `GameAppTests`, and pictures of nine places drawn on the CPU from the game's own triangles with the formulas of the shaders.

The distance between the armor colors and the ground's, in CIE76 and without light on either: hostile red is 59 from the gray and 52 from the brown, where it was 56 from the middle of the olive.

Not checked: nothing was drawn by a GPU.

## Changed on 2026-12-23: the rock is one gray

Stefan saw the ground beside the far land in two flights and liked the far land's look most; asked whether the hub's steep rock should turn gray like it, he answered "grey indeed". So the ground is no longer colored by how steep it is: every triangle is the cool gray `#8F8C88`, and with the brown its fade toward the field's edge is gone. `Game::RockColor` holds the one color. The site glow and the rest of this record stand.

The distances of the armor colors from the brown, above, no longer describe anything drawn. Checked in the cloud with g++ 13: the tests of `GameAppTests` for the ground's mesh and its tiles. Nothing was drawn by a GPU.
