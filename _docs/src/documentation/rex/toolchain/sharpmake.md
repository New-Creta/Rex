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
.venv\Scripts\python pipeline/scripts/build_toolchain.py sharpmake
```

This runs `dotnet build` on `Sharpmake.Application/Sharpmake.Application.csproj`, in release, for .NET Framework 4.7.2 (`net472`).
The build settings (project, configuration and framework) are stored in sharpmake's entry in `pipeline/config/toolchain.json`.

Like [ninja](ninja.md), the binaries are put outside of the source folder, in `.rex/tools/from_source/sharpmake`. This is done by passing `-o` to `dotnet build`, which overrides the output paths in sharpmake's project files.
Sharpmake's project files still put their intermediate files in its own `tmp` folder (`pipeline/toolchain/sharpmake/tmp`), which is ignored by git. Those are kept so builds stay incremental.

## Export
On export, sharpmake is built from source and zipped in the format regis expects when it downloads a tool: `.rex/export/artifacts/v<version>/Sharpmake.zip.001`.
Attach this file to the GitHub release of that version, projects outside of Rex download sharpmake from there.

Exporting the next version of sharpmake (see [Versions](toolchain.md#versions)):
```sh
py _rex.py export sharpmake -tag
```

This doesn't push anything yet, so you can review the result first:
1. The commit (and the `v<version>` tag) is created in the clone of the standalone repository, `.rex/export/sharpmake`.
2. The release archive is created in `.rex/export/artifacts/v<version>/Sharpmake.zip.001`.

Once you're happy with it, push the commit and the tag (the export prints this command for you). The fork's branch is `rex_dev`, not `main`:
```sh
git -C .rex/export/sharpmake push origin rex_dev v<version>
```
Then create the GitHub release for the `v<version>` tag and attach `Sharpmake.zip.001` to it.

To skip the review and push right away, export with `-push`:
```sh
py _rex.py export sharpmake -tag -push
```
**Don't** run the export a second time to push a reviewed export: its tag already exists, so the export would create the next version instead.

Other options:
```sh
# export a specific version instead of the next one
py _rex.py export sharpmake -version 1.0.0 -tag

# export to a different repository, eg. a local clone or another fork, to try out an export
py _rex.py export sharpmake -remote D:/path/to/Sharpmake

# export even if sharpmake has uncommitted changes in Rex
py _rex.py export sharpmake -allow-dirty
```
See [Standalone repositories](../rex_pipeline.md#standalone-repositories) for more on exporting.
