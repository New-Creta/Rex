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
All python scripts of the pipeline run in a python virtual environment in the root of the repository, `.venv`.
`py _rex.py setup` creates it and installs the python packages listed in `pipeline/config/requirements.txt` in it, using [pip's requirements file format](https://pip.pypa.io/en/stable/reference/requirements-file-format/). In Rex, that's regis from source, in editable mode (`-e pipeline/toolchain/rexpy`):
- Editable means regis isn't copied into the virtual environment, it points to its source code. Changing regis is like changing any other code in Rex: edit it and the next command you run uses it.
- pip also installs everything regis depends on, as listed in its `pyproject.toml`, in the virtual environment. Nothing is installed in your global python.

The virtual environment is used by everything that runs a script of the pipeline:
- `_rex.py` itself only uses the python standard library, so it can be started with any python (`py _rex.py ...`). It runs every script it launches with the python of the virtual environment.
- The git hooks (`pipeline/scripts/git/hooks`) are started by git with the first python it finds. They start themselves again with the python of the virtual environment, through `hook_utils.py`, which setup copies into `.git/hooks` together with the hooks.
- The post build script (`source/post_build.py`) is launched by the build with the python of the virtual environment.

To run a script of the pipeline on its own, use the python of the virtual environment, eg. `.venv\Scripts\python pipeline/scripts/build_toolchain.py`, or activate the virtual environment first (`.venv\Scripts\activate`).

### Keeping the virtual environment up to date
Setup only installs regis again when something changed: a hash of `pipeline/config/requirements.txt` and of regis's `pyproject.toml` is written to `.venv/rex_install.json`. A change to either of them (eg. a new dependency) installs the packages again on the next setup, which runs after every pull through the post-merge hook.
When the python the virtual environment was created with is uninstalled (eg. after upgrading python), the virtual environment doesn't work anymore and setup creates it again.

To start from scratch, delete `.venv` and run `py _rex.py setup`.

### IDEs
Most IDEs (eg. VS Code and PyCharm) pick up a `.venv` in the root of the workspace automatically. If not, select `.venv\Scripts\python.exe` as the python interpreter.
The scripts in `pipeline/scripts` also import each other (eg. `import build_toolchain`). Python finds those because they sit next to the script that's running, an IDE doesn't know that. Add `pipeline/scripts` to the IDE's extra paths, eg. for VS Code:
```json
"python.analysis.extraPaths": ["pipeline/scripts"]
```

## Projects outside of Rex
Projects that are exported from Rex (eg. the [Rex Standard Library](../rex_std.md)) don't have the source code of regis.
Their `_rex.py` installs the released version from PyPI in their virtual environment instead, the version is listed in their `pipeline/config/requirements.txt` (eg. `regis==0.1.1`). That file is part of the project's own repository, it's updated by hand when the project needs a newer rexpy.

## Export
On export, the version in `pyproject.toml` is set to the version that's being released.
Unlike ninja and sharpmake there's no release archive: rexpy is released by publishing it to PyPI.

Exporting the next version of rexpy (see [Versions](toolchain.md#versions)):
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
Don't run the export a second time to push a reviewed export: its tag already exists, so the export would create the next version instead.

Other options:
```sh
# export a specific version instead of the next one
py _rex.py export rexpy -version 1.0.0 -tag

# export to a different repository, eg. a local clone or another fork, to try out an export
py _rex.py export rexpy -remote D:/path/to/RexPy

# export even if rexpy has uncommitted changes in Rex
py _rex.py export rexpy -allow-dirty
```
See [Standalone repositories](../rex_pipeline.md#standalone-repositories) for more on exporting.
