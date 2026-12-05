# Rex Standard Library

The Rex Standard Library (`rex_std`, namespace `rsl`) is Rex's replacement for the C++ standard library. All Rex code uses it instead of `std`.

| | |
|---|---|
| Path in Rex | `source/1_engine/rex_std` |
| Standalone repository | [RexStl](https://github.com/RisingLiberty/RexStl) |

It's first party code and part of the engine layer, which is why it lives in `source/1_engine` and not in `source/0_thirdparty` (which only holds code that's downloaded by the setup).
Changing it is like changing any other code in Rex.

## Differences with other engine projects
rex_std is also its own repository, so its sharpmake scripts can't use Rex's project types (eg. `EngineProject`).
Its projects derive from `BasicCPPProject` directly. Rex's sharpmake scripts handle a few things for them:
- They're put in the `1_engine` folder of the solution.
- clang-tidy doesn't run on them when `-disable-clang-tidy-for-thirdparty` is used (the default), as rex_std follows its own conventions.
- They're skipped by Rex's static analysis (`pipeline/scripts/static_analysis`).

## Standalone repository
rex_std is released as its own repository, so projects outside of Rex can use it. Moving code between Rex and that repository is done with `py _rex.py export rex_std` and `py _rex.py import rex_std`, see [Standalone repositories](rex_pipeline.md#standalone-repositories).

The standalone repository uses the same [build pipeline](rex_pipeline.md) as Rex, but Rex doesn't keep a second copy of it:
- On export, Rex's pipeline is added to it: `_rex.py`, `pipeline/scripts` and `pipeline/sharpmake`.
- Files that are specific to rex_std (eg. its solution `pipeline/sharpmake/src/sln.cs` and its `required_externals.json`) are kept in `source/1_engine/rex_std/pipeline`. They take precedence over Rex's files.
- The [toolchain](toolchain/toolchain.md) is not exported as source code. The export writes `pipeline/config/dependencies.json` with the RexPy version to install, and adds Ninja and Sharpmake to its `required_tools.json`, pointing to their released archives.
- On import, the files that were added by the export are skipped, so only rex_std itself is brought back into Rex.
