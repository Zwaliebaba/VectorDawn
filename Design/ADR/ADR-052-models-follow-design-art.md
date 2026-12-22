# ADR-052 — The game's models follow Design/Art

Accepted on 2026-12-22, with the change that implements it. Stefan asked for "a post build step in VectorDawn to copy changed .cmo files from their respective location in Design/Art to VectorDawn/Assets to ensure they are always synced".

## Context

A model is made in `Design/Art` and the game loads a copy of it from `VectorDawn/Assets`. The Blender panel writes both; the scripts in `Design/Art/Model/tools` wrote only the first, and the copy was made by hand.

On the day of this decision 20 models were in both places. 19 were the same, byte for byte. `soldier.cmo` was not: the one in `Design/Art` has 10,320 vertices and 16 clips, and the game's has a newer mesh of 8,944 vertices and 14 clips, which `SoldierRigTests` counted.

## Decision

1. **`VectorDawn.vcxproj` copies the models**, in a target named `SyncModels`. A model is copied when `Assets/Models` or `Assets/Sites` already has a file of that name and the one in `Design/Art` is newer. The folders do not map one to one (`Hub` and `Site` both go to `Sites`), so the name decides.
2. **It runs before the build, not after it.** [A build event does not run when no file needs to be built](https://learn.microsoft.com/cpp/build/specifying-build-events), so a post-build event would miss the case this is for: a changed model and no changed code. And a copy made after the package's files are gathered would reach the game one build late.
3. **`DisableFastUpToDateCheck` is on for this project.** Visual Studio decides by itself whether to start a build, and does not know the files in `Design/Art`. Now it always starts one for `VectorDawn`; the compiler and the linker still skip what did not change.
4. **`Build/CheckProjectFiles.py` fails when a copy differs from its original.** The build changes files that git tracks, and only a commit brings them to anyone else. The check runs on every pull request, also on one that changes only `Design/`, which does not start the Windows build ([ADR-042](ADR-042-ci-runs-side-by-side.md)).
5. **The soldier is one model again.** Stefan chose the game's newer mesh with the two clips it lacked, RunBackward and Jump. The two skeletons are the same in every bone, so the clips were added to the file as they were. `Design/Art/Model/tools/build.py`, which made the older mesh, is removed at Stefan's request, and with it the generator of the rifles.

## What it forecloses

- Changing a model in `Assets` only. The check fails it, and the next newer file in `Design/Art` replaces it.
- The rule that a project file never reads from `Design/` ([ADR-042](ADR-042-ci-runs-side-by-side.md)) has this one exception.

## What it leaves open

- **New models.** One the game does not have yet is not copied: it also has to be listed in the project as deployed content, and code has to load it.
- **Age is the file's time on disk.** An original put back with an old time is not copied. The check finds it.
- **Textures and the landscape** are still copied by hand.
