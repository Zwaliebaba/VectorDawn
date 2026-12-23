# ADR-087 — Escape opens a menu, and the game goes on behind it

Accepted on 2026-12-23, with the code that implements it. Stefan, after playing: "when you press esc you directly leave the game. That is maybe a bit too abrupt". That there is something between Escape and leaving is his; the menu and everything below is this change's pick.

## Context

Escape closed the window at once ([ADR-018](ADR-018-playable-loop-in-the-executable.md)). It is next to keys that are used in a fight, and it is the key that takes a player out of a panel in most games, the terminal's among them.

## Decision

- **Escape goes one step back.** With the terminal's panel open it closes that panel. Otherwise it opens a menu, and with the menu open it closes it.
- **The menu has two choices, Resume and Quit,** and is made as the terminal's panel is: the mouse moves a pointer in place of the camera and a click chooses.
- **It opens with the pointer on Resume,** so that a click that was meant for the fight does not quit.
- **The game does not pause.** The design says so of the terminal ([04-first-outing.md](../04-first-outing.md), section 4), because a server with more players could not, and it holds here for the same reason. The soldier stands, holds its fire and can be hit. The menu says that the game does not pause.
- **Quit closes the window as its close button does,** so that the run report is written as before. The save is written when the money or the modules change ([ADR-042](ADR-042-pay-and-the-save.md)) and does not depend on how the game ends.
- **It can be opened before the server has answered.** There is always a way out.
- **`Game::PanelPointer` holds what the two panels share:** the pointer, and the buttons that stay the panel's until they are let go. It came out of `Game::OrderPanel`.

## What it forecloses

- Leaving with one key. Alt+F4 still does.

## What it leaves open

- Settings, and choosing with the keyboard.
- Pausing while there is one player. The server could, and nothing asks for it yet.
