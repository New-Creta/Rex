# Sharpmake

[Sharpmake](https://github.com/ubisoft/Sharpmake/wiki) generates Rex's solutions and the [ninja](ninja.md) files that are used to build every project. See [Generation](../rex_pipeline.md#generation) for how the generation works and why Sharpmake is used.

Rex uses a fork of Sharpmake that adds a ninja generator, among other things.

| | |
|---|---|
| Path in Rex | `pipeline/toolchain/sharpmake` |
| Standalone repository | [Sharpmake](https://github.com/RisingLiberty/Sharpmake) (branch `rex_dev`), a fork of [ubisoft/Sharpmake](https://github.com/ubisoft/Sharpmake) |
| Built in | `.rex/tools/from_source/sharpmake` |

Not to be confused with `pipeline/sharpmake`, which holds Rex's own sharpmake *scripts*: the C# code that describes Rex's projects and solutions.

## Building
Sharpmake is built at the end of the setup. It requires the [.NET SDK](https://dotnet.microsoft.com/download).
To build it on its own:
```sh
py pipeline/scripts/source_tools.py sharpmake
```

This runs `dotnet build` on `Sharpmake.Application/Sharpmake.Application.csproj`, in release, for .NET Framework 4.7.2 (`net472`).
The build settings (project, configuration and framework) are stored in the `build_from_source` entry of sharpmake in `pipeline/config/components.json`.

Like [ninja](ninja.md), the binaries are put outside of the source folder, in `.rex/tools/from_source/sharpmake`. This is done by passing `-o` to `dotnet build`, which overrides the output paths in sharpmake's project files.
Sharpmake's project files still put their intermediate files in its own `tmp` folder (`pipeline/toolchain/sharpmake/tmp`), which is ignored by git. Those are kept so builds stay incremental.

## Export
On export, sharpmake is built from source and zipped in the format regis expects when it downloads a tool: `.rex/export/artifacts/v<version>/Sharpmake.zip.001`.
Attach this file to the GitHub release of that version, projects outside of Rex download sharpmake from there.

## Bringing in upstream changes
To bring in changes from ubisoft's Sharpmake, merge them into the `rex_dev` branch of the fork, then import that branch into Rex:
```sh
py _rex.py import sharpmake
```
See [Standalone repositories](../rex_pipeline.md#standalone-repositories) for more on importing.
