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
- Ninja and Sharpmake are compiled at the end of the setup by [`source_tools.py`](#building-from-source).

### Building from source
`pipeline/scripts/source_tools.py` builds the tools that need compiling. It's called at the end of `py _rex.py setup`, but it can also be run on its own.
Like every script of the pipeline, it needs the python of the virtual environment:
```sh
# build all of them
.venv\Scripts\python pipeline/scripts/source_tools.py

# build specific tools
.venv\Scripts\python pipeline/scripts/source_tools.py ninja sharpmake
```

The paths of the built executables are written to the tool paths cache (`.rex/tools/tool_paths.json`), the same cache that's used for downloaded tools. The rest of the pipeline doesn't know or care whether a tool was downloaded or built from source.
`py _rex.py validate` checks that the tools are built and that the cache points to them.

The tools are described in `pipeline/config/export.json`, together with the other projects that are released as standalone repositories. Tools with a `build_from_source` entry are built by `source_tools.py`.

## Standalone repositories
Each tool is also released as its own repository, so projects outside of Rex can use it.
Those projects never use the source code of the toolchain. They depend on released versions instead: RexPy is installed from PyPI, Ninja and Sharpmake are downloaded from their GitHub releases.

The standalone repositories are updated with `py _rex.py export`, see [Standalone repositories](../rex_pipeline.md#standalone-repositories).
Each tool's page describes what's specific about its export.

All tools are released with the same version as Rex, which is stored in `rex.version`.
