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
- The git hooks (`pipeline/scripts/git/hooks`) and the post build script (`source/post_build.py`) aren't launched by `_rex.py`, so they put `pipeline/toolchain/rexpy` on `sys.path` themselves. The hooks share this code through `hook_utils.py`, which setup copies into `.git/hooks` together with the hooks.

The setup only installs the python packages regis depends on, as listed in its `pyproject.toml`. pip checks them on every run of `_rex.py`, so a new dependency is picked up automatically.

Changing regis is like changing any other code in Rex: edit it and the next command you run uses it.

## Projects outside of Rex
Projects that are exported from Rex (eg. the [Rex Standard Library](../rex_std.md)) don't have the source code of regis.
Their `_rex.py` installs the released version from PyPI instead, the version is stored in their `pipeline/config/dependencies.json`. That file is written by the export.

## Export
On export, the version in `pyproject.toml` is set to the version that's being released.
Unlike ninja and sharpmake there's no release archive: rexpy is released by publishing it to PyPI.

Exporting rexpy with the version in `rex.version`:
```sh
py _rex.py export rexpy -tag
```

This doesn't push anything yet, so you can review the result first.
The commit (and the `v<version>` tag) is created in the clone of the standalone repository, `.rex/export/rexpy`.

Once you're happy with it, push the commit and the tag (the export prints this command for you):
```sh
git -C .rex/export/rexpy push origin main v<version>
```

Then build the package and upload it to PyPI from the export clone. The `dist` folder is ignored by git.
```sh
cd .rex/export/rexpy
py -m pip install --upgrade build twine
py -m build
py -m twine upload dist/*
```
PyPI never accepts the same version twice, so a version can only be released once. Make sure `dist` only contains the version you're releasing.
To try a release first, upload to [TestPyPI](https://test.pypi.org) with `py -m twine upload --repository testpypi dist/*`.

To skip the review and push the commit and tag right away, export with `-push`. Publishing to PyPI is always a separate step.
```sh
py _rex.py export rexpy -tag -push
```
Don't run the export a second time to push a reviewed export: the tag already exists, so `-tag` fails.

Other options:
```sh
# export a specific version instead of the one in rex.version
py _rex.py export rexpy -version 1.0.0 -tag

# export to a different repository, eg. a local clone or another fork, to try out an export
py _rex.py export rexpy -remote D:/path/to/RexPy

# export even if rexpy has uncommitted changes in Rex
py _rex.py export rexpy -allow-dirty
```
See [Standalone repositories](../rex_pipeline.md#standalone-repositories) for more on exporting.
