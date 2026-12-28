# VectorDawn
Vector Dawn: a new world, a new order

## Design

Design documents live in [`Design/`](Design/). Start with the [design foundation](Design/00-foundation.md).

The [multi-agent implementation plan](Design/07-multi-agent-implementation-plan.md) includes the execution prompt, task dependencies and verification criteria.

## Engineering rules

How code is written here is in [`AGENTS.md`](AGENTS.md).

## MSIX packaging

Restore the packages listed in `VectorDawn/VectorDawn/packages.config` and build the solution. The existing project uses standalone MSIX build tooling, not the Windows App SDK. To generate an unsigned Debug x64 package through the solution:

```powershell
msbuild VectorDawn\VectorDawn.slnx /t:Build /p:Configuration=Debug /p:Platform=x64 /p:GenerateAppxPackageOnBuild=true /p:AppxPackageSigningEnabled=false /m
```

The package identity and publisher in `Package.appxmanifest` are provisional. Before installation or distribution, choose the publisher and sign with a trusted certificate whose subject matches it. The separate `app.manifest` supplies application compatibility and DPI settings.
