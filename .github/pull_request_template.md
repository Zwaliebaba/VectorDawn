<!--
  AGENTS.md §7 is the checklist this mirrors. Delete the parts that do not apply; do not delete
  the parts that do because they are inconvenient.
-->

## What this changes

<!-- One paragraph. What the change does, not what you did to make it. -->

## Why

<!-- The problem, or the decision this implements. Link the ADR if there is one; add one under
     Design/ADR/ if this change IS a decision (AGENTS.md §6). -->

## How it was verified

<!-- Be specific and be honest. "Builds clean, not run" and "builds and runs" are different
     claims. Say which configurations you actually built. -->

- [ ] Builds clean through the solution: `Debug|x64`, `Release|x64` and `Release|ARM64` (CI builds all three — AGENTS.md §6)
- [ ] Every test suite runs and passes
- [ ] `python Build\CheckProjectFiles.py`
- [ ] `python Build\CheckFormat.py`
- [ ] `python Build\RunClangTidy.py`
- [ ] Ran the executable (**required** if this touches rendering, input, audio or presentation)

<!-- A checker with nothing to check still runs and still has to pass. If this PR changes a
     checker, `python Build\TestCheckers.py` belongs on the list above, with a new test. -->

## Conformance

- [ ] Naming follows AGENTS.md §1 — `_` on parameters, `m_` on class state, `UPPER_CASE`
      constants, `PascalCase` enumerators, no `I`/`C`/`Base` affixes
- [ ] New, removed or moved files are in the `.vcxproj` **and** the `.filters`
- [ ] A new project was added to `.clang-tidy`'s `HeaderFilterRegex`, or this PR adds none
- [ ] Debug and Release still agree on everything AGENTS.md §3 says they must
- [ ] No warning silenced, no `ConformanceMode`/`LanguageStandard`/`WarningLevel` changed
- [ ] No new third-party dependency (R14)
- [ ] Only the lines the task required were changed

## Anything you had to bend

<!-- Rules you deviated from and why, assumptions you made, things you noticed but left alone.
     An empty section here is a claim; make sure it is true. -->
