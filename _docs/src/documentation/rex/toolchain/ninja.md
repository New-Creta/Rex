# Ninja

[Ninja](https://ninja-build.org) is the build system that runs Rex's builds. [Sharpmake](sharpmake.md) generates ninja files for every project and `py _rex.py build` runs them.
Ninja files are used instead of IDE specific project files, as they work the same on every platform and in every IDE.

| | |
|---|---|
| Path in Rex | `pipeline/toolchain/ninja` |
| Standalone repository | [ninja](https://github.com/RisingLiberty/ninja), a fork of [ninja-build/ninja](https://github.com/ninja-build/ninja) |
| Built in | `.rex/tools/from_source/ninja` |

## Building
Ninja is automatically built at the end of the setup, as it needs the C++ compiler that the setup installs.
To build it on its own:
```sh
.venv\Scripts\python pipeline/scripts/build_toolchain.py ninja
```

The first build bootstraps ninja with its own `configure.py --bootstrap`, which builds it outside of its source folder, in `.rex/tools/from_source/ninja`.
After that, builds are incremental: the bootstrap executable rebuilds `ninja.exe`. A running executable can't rebuild itself on Windows, that's why the bootstrap executable is used.

The build folder remembers where the source code was when it was configured. When that changes (eg. checking out a branch where ninja lives somewhere else), ninja is bootstrapped again.

### Troubleshooting
- **The bootstrap can't find its own executables**: some shells set `NoDefaultCurrentDirectoryInExePath`, which stops Windows from running executables from the current folder. The bootstrap relies on that, so `build_toolchain.py` clears the variable for the processes it launches.
- **Something is wrong with the build folder**: delete `.rex/tools/from_source/ninja` and build again, it's bootstrapped from scratch.

## Export
On export, ninja is built from source and zipped in the format regis expects when it downloads a tool: `.rex/export/artifacts/v<version>/Ninja.zip.001`.
Attach this file to the GitHub release of that version, projects outside of Rex download ninja from there.

Exporting the next version of ninja (see [Versions](toolchain.md#versions)):
```sh
py _rex.py export ninja -tag
```

This doesn't push anything yet, so you can review the result first:
1. The commit (and the `v<version>` tag) is created in the clone of the standalone repository, `.rex/export/ninja`.
2. The release archive is created in `.rex/export/artifacts/v<version>/Ninja.zip.001`.

Once you're happy with it, push the commit and the tag (the export prints this command for you):
```sh
git -C .rex/export/ninja push origin master v<version>
```
Then create the GitHub release for the `v<version>` tag and attach `Ninja.zip.001` to it.

To skip the review and push right away, export with `-push`:
```sh
py _rex.py export ninja -tag -push
```
Don't run the export a second time to push a reviewed export: its tag already exists, so the export would create the next version instead.

Other options:
```sh
# export a specific version instead of the next one
py _rex.py export ninja -version 1.0.0 -tag

# export to a different repository, eg. a local clone or another fork, to try out an export
py _rex.py export ninja -remote D:/path/to/ninja

# export even if ninja has uncommitted changes in Rex
py _rex.py export ninja -allow-dirty
```
See [Standalone repositories](../rex_pipeline.md#standalone-repositories) for more on exporting.
