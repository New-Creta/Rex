# Toolchain

The toolchain is the set of tools Rex's [build pipeline](../rex_pipeline.md) is made of. Their source code lives in the Rex repository, in `pipeline/toolchain`.

| Tool | Path in Rex | What it does | Standalone repository |
|---|---|---|---|
| [RexPy](rexpy.md) | `pipeline/toolchain/rexpy` | The python framework (`regis`) every pipeline script is built on | [RexPy](https://github.com/RisingLiberty/RexPy) |
| [Ninja](ninja.md) | `pipeline/toolchain/ninja` | Runs the builds | [ninja](https://github.com/RisingLiberty/ninja) |
| [Sharpmake](sharpmake.md) | `pipeline/toolchain/sharpmake` | Generates the solutions and ninja files | [Sharpmake](https://github.com/RisingLiberty/Sharpmake) |

`pipeline/toolchain` holds the tools Rex is *built with*. Not to be confused with `source/4_tools`, which holds tools that are *built with Rex*.

## Using the toolchain from source
While developing Rex, every tool of the toolchain is used straight from its source code in the repository. They're never downloaded.
A change to any of them is picked up by the next setup, generation or build, there's no need to release them first.

- RexPy is installed from source in the python virtual environment (`.venv`) that setup creates, see [RexPy](rexpy.md#how-rex-uses-it).
- Ninja and Sharpmake are compiled at the end of the setup by [`build_toolchain.py`](#building-from-source).

### Building from source
`pipeline/scripts/build_toolchain.py` builds the tools that need compiling. It's called at the end of `py _rex.py setup`, but it can also be run on its own.
Like every script of the pipeline, it needs the python of the virtual environment:
```sh
# build all of them
.venv\Scripts\python pipeline/scripts/build_toolchain.py

# build specific tools
.venv\Scripts\python pipeline/scripts/build_toolchain.py ninja sharpmake
```

The paths of the built executables are written to the tool paths cache (`.rex/tools/tool_paths.json`), the same cache that's used for downloaded tools. The rest of the pipeline doesn't know or care whether a tool was downloaded or built from source.
`py _rex.py validate` checks that the tools are built and that the cache points to them.

The tools that are built from source are described in `pipeline/config/toolchain.json`: where their source is, how they're built (`kind`) and the name they get in the tool paths cache (`config_name`).

A tool's `kind` describes how it's built:
- `ninja_bootstrap`: ninja's own bootstrap procedure (`configure.py --bootstrap`). Only ninja builds this way.
- `dotnet`: `dotnet build` on a .NET project, with the `project`, `configuration` and `framework` from the tool's entry. Sharpmake builds this way, and so can any other .NET tool, without changing `build_toolchain.py`.

## Standalone repositories
Each tool is also released as its own repository, so projects outside of Rex can use it.
Those projects never use the source code of the toolchain. They depend on released versions instead: RexPy is installed from PyPI, Ninja and Sharpmake are downloaded from their GitHub releases.

The standalone repositories are updated with `py _rex.py export`, see [Standalone repositories](../rex_pipeline.md#standalone-repositories).
Each tool's page describes what's specific about its export.

### Versions
Every tool is released as `<rex major>.<rex minor>.<patch>`, where the patch is counted per tool. Export picks the next patch from the tags in the tool's standalone repository: if Rex is on 0.1 and ninja's highest tag is `v0.1.3`, the next ninja release is `0.1.4`. The first release after Rex moves to a new minor version is `<major>.<minor>.1`.
Only the major and minor version of `rex.version` are used, Rex's own patch can change without releasing any of its tools.

### Projects that depend on the toolchain
A project that's released from Rex and uses the toolchain (eg. the [Rex Standard Library](../rex_std.md)) picks the released versions it uses itself, in its own repository: `pipeline/config/dependencies.json` for RexPy and `pipeline/config/required_tools.json` for Ninja and Sharpmake. Export never changes them, they're updated by hand.

To catch an export that needs a newer version of a tool, such a project lists tests in `pipeline/config/export.json`. Each test is a command line, eg.
```json
"tests": [
  "py _rex.py setup",
  "py _rex.py generate",
  "py _rex.py build",
  "py _rex.py unit-test"
]
```
After the export commit is created, these commands run in order in the root of a fresh checkout of it, `.rex/export/tests/<name>`, exactly like they would when typed in a terminal there. Rex's own virtual environment is removed from their environment, so they only use the project's own dependencies. If one fails, the export isn't tagged or pushed.
Any command can be added as a test, and the same commands can be run by hand in that checkout to investigate a failure.
When that's because it needs a change in one of the tools, release that tool first, then bump its version in the project and export again.
