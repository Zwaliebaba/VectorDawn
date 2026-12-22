# ADR-044 — Every shader is compiled to shader model 6.7

Accepted on 2026-12-22. Decided by the project owner: "can you standardize all shaders on 6.7 and not 5.1 anymore?" Amends [ADR-012](ADR-012-renderer-shape.md).

## Context

ADR-012 compiled the shaders to shader model 5.1. That is the last model `fxc` knows, and `fxc` gets no new features. Everything Direct3D 12 has gained in shaders since then (wave operations, 16-bit types, mesh shaders, ray tracing, bindless resources) needs shader model 6, which `dxc` compiles.

## Decision

- **One model for the whole tree: 6.7.** `NeuronClient.vcxproj` states `<ShaderModel>6.7</ShaderModel>` once, for all shaders. `Build/CheckProjectFiles.py` fails a project where a shader has another model or none.
- **The compiler is the `dxc` of the Windows SDK.** `FXCompile` runs it instead of `fxc` for shader model 6 and up. No package is added (R14), and the bytecode still goes into the executable through the generated headers.
- **What a shader debugger needs goes in a `.pdb` beside the generated header**, in Debug and Release alike, and not into the executable. `fxc` put it in the bytecode of a Debug build. `dxc` warns about that, and a warning fails the build.
- **The Direct3D runtime is the one in Windows.** The DirectX Agility SDK, which carries a newer runtime with the game, stays off the list of R14.
- **The game checks before it draws.** `GraphicsDevice` takes the first hardware adapter that has feature level 12.0 and shader model 6.7. When there are hardware adapters and only the shader model is missing, the game stops with a message that says to update Windows and the driver. It does not fall back to the software rasterizer, because that would hide a fixable cause behind a very slow picture. The software rasterizer is still used when there is no hardware adapter, and is held to the same check.

## What it costs

- **A floor under Windows and the driver.** Both have to know shader model 6.7. Windows 10 does not have it without the Agility SDK, so the game no longer runs there.
- **The advanced texture operations of 6.7 are still optional.** A device can have the model without them. A shader that uses one needs a check of its own.

- **MSBuild's `UseMultiToolTask` is out.** With it, `FXCompile` starts `fxc` whatever the shader model says, and the build fails with `Unsupported shader model specified "vs_6_7"`. CI used it to compile the files of a project side by side ([ADR-042](ADR-042-ci-runs-side-by-side.md)) and now does that with `/MP`.

## What it leaves open

- **The Agility SDK**, if a release has to reach Windows versions that lack the model. That is a package, and a decision of its own.

## How it was checked

All eight shaders compile without warnings to the 6.7 profiles under `dxc` 1.8.2505 on Linux, and under the Windows SDK's `dxc` in CI. CI has no graphics card, so it shows that they compile and not that they draw.

The owner's PC was asked on 2026-12-22 through the same Direct3D call, without the Agility SDK: its Adreno X1-85 (driver 31.0.137.0, Windows build 26300) has feature level 12.0 and reports 6.7 as its highest model, also when asked for 6.8 and 6.9. So **6.7 is the ceiling on that PC as well as the floor of the game**.
