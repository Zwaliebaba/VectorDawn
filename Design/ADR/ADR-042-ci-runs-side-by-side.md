# ADR-042 — CI runs side by side

Accepted on 2026-12-22, with the workflow that implements it. Stefan asked why CI took so long and chose all five changes below.

## Context

One Windows job did everything in a row. The step times GitHub keeps for the 209 runs up to that day say where the time went. In run 51093741639, on a tree of 150 translation units, the job took 507 s:

| Step | Seconds |
|---|---|
| Build | 190 |
| Run clang-tidy | 185 |
| Run the tests | 60 |
| Everything else | 72 |

The three other full runs of that afternoon took 533, 656 and 683 s. Runners differ in speed: a step that does the same work every time, the checkers' tests, took 13 to 27 s.

- **The build** passed `/m`, which runs projects side by side, and compiled the files within a project one after the other. The last two large ones wait in line, GameAppTests for GameApp, and the last 54 to 126 s of the build had one or two projects compiling on four cores.
- **The tests** took about 20 s of their step. For 38 to 53 s before that the step printed nothing, while `vswhere` searched all of Visual Studio for `vstest.console.exe`.
- **clang-tidy** already used every core. It waited for the build and the tests all the same.
- **Half of the failures**, 14 of 28, were `CheckProjectFiles.py`, which takes a second and needs no Windows.
- **20 of 125 pull request runs** changed nothing but `Design/` and Markdown.

## Decision

1. The folder of `vstest.console.exe` is named.
2. The build passes `UseMultiToolTask`, which compiles the files of a project side by side, and `EnforceProcessCountAcrossBuilds`, which holds all projects together to one compiler per core. They are on CI's command line only; no project file changes. (Since [ADR-044](ADR-044-shader-model-6-7.md) it is `/MP` instead, from the `CL` environment variable of that step.)
3. clang-tidy runs beside the build, on two machines with half of the translation units each (`RunClangTidy.py --shard 1/2`). It makes the shader headers itself, with the `FxCompile` target through the solution.
4. `CheckProjectFiles.py` runs in the Linux job, before anything is downloaded. That job takes clang-format from pip and not from apt, which once took nine minutes over one package and ran the job into its limit. The two builds of 18.1.3 gave the same output for all 262 source files in three styles.
5. The Linux job is a workflow of its own, `checks.yml`, that always runs. `build.yml` does not start when only `Design/` and Markdown changed.

## What it saved

The first full run, 51110468335, was done 189 s after it started, on the same 150 translation units and the same 613 tests:

| Job | Seconds | In it |
|---|---|---|
| Debug\|x64 | 183 | build 119, tests 24 |
| clang-tidy 1/2 | 114 | checkers' tests 16, shader headers 12, clang-tidy 53 |
| clang-tidy 2/2 | 152 | shader headers 12, clang-tidy 99 |
| Checkers (Linux) | 15 | |

- After the second to last test suite was linked, the build had 27 s left, where it had 54 to 126 s before.
- `VSTest` printed its first line about 2 s after the step began, where it took 38 to 53 s before.
- It is one run, and part of the gain may be a fast runner: the build took 190 to 240 s on this tree before, on machines of unknown speed. A shader step that took 12 s here took 50 s on a slower one.

## What it forecloses

- A source, test or project file that reads from `Design/`. CI would not run when that file changes.
- Making `Debug|x64` or clang-tidy a required check as things stand. GitHub leaves a required check waiting forever when a path filter skipped its workflow; the filter would have to move into the jobs first.

## What it leaves open

- **Three Windows machines instead of one.** Each can wait in GitHub's queue. That wait is normally 3 s, but 59 of 208 Windows jobs waited more than 30 s and some more than ten minutes.
- **`UseMultiToolTask` is experimental** by [Microsoft's own description](https://devblogs.microsoft.com/cppblog/improved-parallelism-in-msbuild/). If it misbehaves, `/MP` is the other way. (It did: it runs `fxc` for shaders that need `dxc`, see ADR-044.)
- **main is built again after a merge**, often on the tree the pull request was just built on: 39 of 84 times. It costs no one's waiting time, and on two of those 39 a test that measures time failed on the second machine.
- **Pull requests of more than 3,000 files.** GitHub's path filter reads the first 3,000.
