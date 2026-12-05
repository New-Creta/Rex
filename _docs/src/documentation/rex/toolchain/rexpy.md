# RexPy

RexPy is the python framework the entire [build pipeline](../rex_pipeline.md) is built on. Its python package is called `regis`.
Every script launched by `_rex.py` imports regis for things like diagnostics, finding the root of the repository, downloading tools and running sharpmake.

| | |
|---|---|
| Path in Rex | `pipeline/toolchain/rexpy` |
| Python package | `regis` (`pipeline/toolchain/rexpy/regis`) |
| Standalone repository | [RexPy](https://github.com/RisingLiberty/RexPy) |
| Released on | [PyPI](https://pypi.org/project/regis/) |

## How Rex uses it
Rex never installs regis, it imports it from source:
- `_rex.py` puts `pipeline/toolchain/rexpy` at the front of `sys.path` and of the `PYTHONPATH` environment variable, so every script it launches uses the same source.
- The git hooks (`pipeline/scripts/git/hooks`) and the post build script (`source/post_build.py`) aren't launched by `_rex.py`, so they put `pipeline/toolchain/rexpy` on `sys.path` themselves.

The setup only installs the python packages regis depends on, as listed in its `pyproject.toml`. pip checks them on every run of `_rex.py`, so a new dependency is picked up automatically.

Changing regis is like changing any other code in Rex: edit it and the next command you run uses it.

## Projects outside of Rex
Projects that are exported from Rex (eg. the [Rex Standard Library](../rex_std.md)) don't have the source code of regis.
Their `_rex.py` installs the released version from PyPI instead, the version is stored in their `pipeline/config/dependencies.json`. That file is written by the export.

## Export
On export, the version in `pyproject.toml` is set to the version that's being released.

After exporting, publish the package to PyPI from the export clone in `.rex/export/rexpy`.
PyPI never accepts the same version twice, so a version can only be released once.
