# Ninja

[Ninja](https://ninja-build.org) is the build system that runs Rex's builds. [Sharpmake](sharpmake.md) generates ninja files for every project and `py _rex.py build` runs them.
Ninja files are used instead of IDE specific project files, as they work the same on every platform and in every IDE.

| | |
|---|---|
| Path in Rex | `pipeline/toolchain/ninja` |
| Standalone repository | [ninja](https://github.com/RisingLiberty/ninja), a fork of [ninja-build/ninja](https://github.com/ninja-build/ninja) |
| Built in | `.rex/tools/from_source/ninja` |

## Building
Ninja is built at the end of the setup, as it needs the C++ compiler that the setup installs.
To build it on its own:
```sh
py pipeline/scripts/source_tools.py ninja
```

The first build bootstraps ninja with its own `configure.py --bootstrap`, which builds it outside of its source folder, in `.rex/tools/from_source/ninja`.
After that, builds are incremental: the bootstrap executable rebuilds `ninja.exe`. A running executable can't rebuild itself on Windows, that's why the bootstrap executable is used.

The build folder remembers where the source code was when it was configured. When that changes (eg. checking out a branch where ninja lives somewhere else), ninja is bootstrapped again.

### Troubleshooting
- **The bootstrap can't find its own executables**: some shells set `NoDefaultCurrentDirectoryInExePath`, which stops Windows from running executables from the current folder. The bootstrap relies on that, so `source_tools.py` clears the variable for the processes it launches.
- **Something is wrong with the build folder**: delete `.rex/tools/from_source/ninja` and build again, it's bootstrapped from scratch.

## Export
On export, ninja is built from source and zipped in the format regis expects when it downloads a tool: `.rex/export/artifacts/v<version>/Ninja.zip.001`.
Attach this file to the GitHub release of that version, projects outside of Rex download ninja from there.
