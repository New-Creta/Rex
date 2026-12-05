# Build Pipeline

## Introduction
Rex's entire building pipeline, going from setting up the initial setup to the actual build process, generation and testing is written in python. This is done to allow quick iteration which would be more of hassle in C# or C++.

For quick iteration, `generate_project_files.bat` is provided which performs the setup and generates a default Visual Studio solution. 

Every system in the pipeline has the same interface which is the _rex.py python script, sitting at the root of the project. This script will call into various script that are stored internally. These reason for this is to keep the root of the project as minimalistic as possible.
Each script that the root script calls is only supposed to launch multiple intermediate steps and not do much work on its own.

Most build scripts have a `-clean` command which pretends the script is run for the very first time. This just deletes the output folders before running the script.

The intermediate directory for everything related to rex is the `.rex` folder sitting in the root of the project. This acts similar to `.git`, `.vs` and `.vscode` which are intermediate folders of other programs.
This is done so that it's very easy to start the project from scratch, just delete the `.rex` folder and you're developing again as if it was the very first time.

If at any point you think there's something wrong with your setup, run the validation script by running `py _rex.py validate` or `validate.bat` to check your local setup

## Setup

### Root script
To setup Rex Engine after an initial clone from [github](https://github.com/New-Creta/Rex) run [`_rex.py setup`](../../../_rex_.py)

The source code of `rexpy` aka `regis` is part of the repository (`pipeline/toolchain/rexpy`). `_rex.py` uses that source code directly, it's never installed from PyPI. The setup only installs the python packages regis depends on. All scripts launched by `_rex.py`, the git hooks and the post build script import regis from `pipeline/toolchain/rexpy`.
After this, it'll call the actual setup script located in [`pipeline/scripts/setup.py`](../../../build/scripts/setup.py) which will continue setting up your machine for rex engine development.

Projects exported from Rex (eg. rex standard library, see [Components](#components)) don't have the source of rexpy. Their `_rex.py` installs the released version of rexpy that's written in their `pipeline/config/dependencies.json` instead.

### Setup script

This is the actual setup script that goes through the full setup pipeline
[`setup.py`](../../../_builds/scripts/setup.py) will read some configuration files, looking for dependencies needed for by Rex Engine based on your platform (only Windows is support at time of writing)
These dependencies are found in the various config json files located in `pipeline/config`.

All installations will add a version file to the dependency that's installed to cache which one you downloaded. This is to avoid redownloading already installed dependencies, which allows us to use an incremental setup.

there are 4 json files located in this folder
### [**settings.json**](../../../pipeline/config/settings.json)
This is data file containing settings for various stages in the build pipeline and is not just used by the setup process. it holds information how the intermediate folder is called, build folder, source folder, ...

This is done so that we don't hardcode these paths in various different tools. By keeping them in this file and using a well known format (json format) it's very easy to access this data, in any tool (using any language).

### [**required_libs.json**](../../../pipeline/config/required_libs.json)
This is a data file containing information which libraries are required to develop rex on your platform. eg

If these dependencies aren't found, it'll download these over the network and cache their install paths. (eg. Windows -> Windows SDK).

### [**required_tools.json**](../../../pipeline/config/required_tools.json)
Similar to [`required_libs.json`](../../../pipeline/config/required_libs.json) this file contains information which tools are required to develop rex on your platform.

Some examples for these tools are:
- compiler
- linker
- clang-tidy
- ...

Ninja and Sharpmake are not in this list, as Rex builds them from source (`pipeline/toolchain/ninja` and `pipeline/toolchain/sharpmake`).
This happens at the end of the setup, as ninja needs the compiler that's installed by the setup. Sharpmake needs the [.NET SDK](https://dotnet.microsoft.com/download).
This is done by [`source_tools.py`](../../../pipeline/scripts/source_tools.py) and can also be run on its own: `py pipeline/scripts/source_tools.py [ninja] [sharpmake]`.
Ninja is built in `.rex/tools/from_source/ninja`, sharpmake is built in `pipeline/toolchain/sharpmake/tmp`.

More on these tools later.

### [**required_externals.json**](../../../pipeline/config/required_externals.json)
For those familiar with Git, this file acts as a description file for the submodules of Rex. 

The reason why they're not stored in a submodule file using Git functionality to clone these dependencies is because it's much faster to store these dependencies in a repository somewhere and manually track which version is needed by your branch.
The added bonus is that we don't have to deal with modules depending on each other, making them harder to track in version control.

Some Examples (Windows):
```sh
# Will do an initial setup.
# Updating non-cached paths and cached paths that no longer exist
py _rex.py setup

# Same as initial setup but will clean intermediates first
py _rex.py setup -clean
```

## Components
Some projects live inside the Rex repository but are also released as standalone repositories. These are called components and are described in [`components.json`](../../../pipeline/config/components.json).

| Component | Path in Rex | Standalone repository |
|---|---|---|
| rexpy | `pipeline/toolchain/rexpy` | [RexPy](https://github.com/RisingLiberty/RexPy) |
| ninja | `pipeline/toolchain/ninja` | [ninja](https://github.com/RisingLiberty/ninja) |
| sharpmake | `pipeline/toolchain/sharpmake` | [Sharpmake](https://github.com/RisingLiberty/Sharpmake) |
| rex_std | `source/1_engine/rex_std` | [RexStl](https://github.com/RisingLiberty/RexStl) |

The tools Rex's build pipeline is made of live in `pipeline/toolchain`. Not to be confused with `source/4_tools`, which holds tools built with Rex.
`rex_std` is part of the engine layer, as it's first party code. It's not linted by clang-tidy and static analysis, as it follows its own conventions.

While developing Rex, every component is used from source. A change to any of them is picked up by the next setup, generation or build.

All components are released with the same version as Rex, which is stored in `rex.version`.

### Exporting
`py _rex.py export <component>` turns a component into a commit for its standalone repository.
The standalone repository is cloned in `.rex/export/<component>`, its content is replaced with the component as it is in Rex and the result is committed.
Only files tracked by git are exported. By default the export refuses to run when the component has uncommitted changes, use `-allow-dirty` to export them anyway.

- `-tag` tags the commit with `v<version>`.
- `-push` pushes the commit (and tag). Without it, nothing leaves your machine, so you can review the export first.
- `-version <version>` overrides the version from `rex.version`.
- `-remote <url or path>` exports to a different repository than the one in `components.json`.

Some components get extra treatment on export:
- **rexpy**: the version in `pyproject.toml` is set to the release version.
- **ninja** and **sharpmake**: they're built from source and zipped in the format regis expects when downloading tools (`.rex/export/artifacts/v<version>/Ninja.zip.001`). Attach this file to the GitHub release of that version, as projects depending on these tools download them from there.
- **rex_std**: rex_std uses the same build pipeline as Rex. Its own copy of the pipeline is not kept in Rex, it's added on export: `_rex.py`, `pipeline/scripts` and `pipeline/sharpmake` come from Rex. Files that are specific to rex_std (eg. its solution `pipeline/sharpmake/src/sln.cs` and its `required_externals.json`) are kept in `source/1_engine/rex_std/pipeline` and take precedence.
  Its dependencies are not exported as source. The export writes `pipeline/config/dependencies.json` with the rexpy version to install, and adds ninja and sharpmake to its `required_tools.json`, pointing to their released archives.

Releasing everything for a new version:
```sh
py _rex.py export all -tag
# review the commits in .rex/export/*, then push them
# create the GitHub releases for ninja and sharpmake with the archives in .rex/export/artifacts/v<version>
# publish rexpy to PyPI from .rex/export/rexpy
```

### Importing
Changes made in a standalone repository (eg. merging upstream ninja or sharpmake changes into the forks) are brought back into Rex with `py _rex.py import <component>`.
It copies the content of the component's branch into Rex and stages the changes. Use `-source <url or path>` to import from somewhere else, eg. a local clone, and `-ref <ref>` to import a specific branch, tag or commit.
Files that are added by the export (the shared build pipeline and the generated files) are not imported.

## Generation
Rex Engine uses a custom [Sharpmake](https://github.com/RisingLiberty/Sharpmake) for its generation. 

### Sharpmake
[Sharpmake](https://github.com/ubisoft/Sharpmake/wiki) is a build tool, written in C# and who's build scripts are also written in C#. We chose sharpmake as the build tool for Rex due to its extended debug possibilities. Because the build scripts themselves are written in C# this allows you to debug them in an IDE with breakpoints, printing, callstack tracing, ...

Another benefit of using C# is it allows you to run actual C# code while you're generating, giving almost limitless possibilities of what you do during generation, this is much harder to do in other build tools (eg. CMAKE, Premake, NMake, ..)

#### **Rex Additions**
The vanilla version of Sharpmake is very powerful, it is however mainly used for `Visual Studio` which is very focussed on `Windows`. It does support `XCode` projects among other things, but we didn't want to have different project files on different platforms. This would also make CI much harder. 

That's why we added support for `Ninja` to Sharpmake.

### [**Ninja**](https://ninja-build.org)
*Ninja is a small build system with a focus on speed*

We use ninja files for building the engine as those files are cross platform.
Vanilla sharpmake doesn't support ninja however, so this was added.

### **Unity Builds**
Also known as combi builds and jumbo builds.

Note: this has nothing to do with the Unity game engine.

A unity build allows the build system to merge source files together, creating 1 big source file. This is simply done with C++ include statements including different .cpp files into intermediate .cpp files. 

These intermediate files are then passed on to the compiler which improves compilation times a lot as the compiler doesn't have to open as many files and can parse more files in 1 go.

Note: Files modified on disk, are excluded from unity files to improve compilation. They also have optimizations disabled so it's easier to debug them.

### Generation Script
The generate script itself is just a wrapper around a sharpmake call.

It'll scan for all sharpmake files recursively in 3 different folders
- build folder (this holds the core scripts used by all the other scripts)
- source folder (each project has at least 1 sharpmake script in its root)
- test folder (each project has at least 1 sharpmake script in its root)

all these files are then passed on to sharpmake and executed.

Because the generation script is a wrapper around a sharpmake call, the script itself doesn't own the commandline arguments, these are owned by Sharpmake.
We needed a way to let sharpmake communicate with the python script and back so that we don't have to maintain the same list of commandlines twice, once in sharpmake and once in the python script. We've achieved this by creating a `default_config.json` file that lives next to the sharpmake build sources

The first time the generation is called through the root script, the default config file is read and used to create the arguments for the generation. If a previous generation already occurred however, the settings for this configuration is used, but you can default back to the default settings by using `-use_default_config` commandline argument. The script will always create a `config.json` file in the intermediate build folder which is passed to sharpmake. Sharpmake will read this config file and use it to initialize the generation pipeline.

There's only 1 extra commandline argument supported by the generate script which is `-sharpmake_args`. This is to allow a user to pass in arguments that are supported by the native sharpmake executable

We support Visual Studio and Visual Studio Code as IDEs. These just act as text editors as they in turn call into the build pipeline and build the ninja files which are always generated.

Some Examples (Windows):
```sh
# Default generation (using previous settings if found).
py _rex.py generate

# List all the possible configuration settings, no generation gets performed.
py _rex.py generate -h

# Default generation (using previous settings if found) but add unit tests
py _rex.py generate -enable-unit-tests 

# Default generation (using previous settings if found) but add unit tests and code coverage
py _rex.py generate -enable-unit-tests -enable-code-coverage 

# Default generation (using previous settings if found) but add unit tests, code coverage and a Visual Studio 19 solution
py _rex.py generate -enable-unit-tests -enable-code-coverage -IDE VisualStudio19

# Default generation using the default settings
py _rex.py generate -use_default_config

# Default generation (using previous settings if found) but single threaded
py _rex.py generate -sharpmake_args /multithreaded(false)
```

### Code Generation
The generation step also generates code. The settings for code generation for a particular project are located in the `config` folder and follow the same folder structure as their source root directory. These settings indicate what gets generated and where it gets generated.

Sharpmake supports enum and array generation.

A code generation object always has a `key`. multiple projects can have an object with the same key and it's `content` will be merged together in the final source file.
A key should have 1 and only 1 owner. An owner is a project's code generation object. This owner needs to specify the following
- `Type` - What are we generating? can be `Enum` or `Array`
- `Filepath` - This is the file where the code will be generated in

for `Enums` the following needs to be specified
- `ClassName` - This is the name of the enum class to be generated

for `Arrays` the following needs to be specified
- `Name` - This is the name of the variable that'll hold the content of the array
- `ElementType` - This is the type the array will hold
- `Includes` - This is the files that need to be included at the top of the file

### Debugging Generation
When adding a Visual Studio solution, a C# project is added automatically holding the sharpmake scripts used for the generation. 
If you select this project as your startup project and run it like you would run any other project, you can debug the sharpmake scripts.

This allows you to step through the generation process with breakpoints, inspect variables, ..

## Building
Building through Visual Studio and Visual Studio Code works the same as you would otherwise. We leverage the IDE's ability to run commandlines as build steps.
These commandlines call into the actual build script which perform a build of a project in a specified configuration using a specified compiler.

As mentioned above, the build script takes in the project, configuration and compiler you want to build with. It'll call the ninja files and their dependencies (if specified) and creates their output targets.

After each build the `build_projects.json` file in the intermediate build folder is updated. This json file acts as a cache for the launch script so it knows what it can launch.

### Build Types
We have a few different kind of build types aka configurations, some are only supported with Clang as they are sanitizers.
The different builds types are

- Debug: No optimizations enabled. All debug information is available.
- Debug Opt: Optimized version of Debug build.
- Release: All optimizations enabled, no debug information is available.
- Coverage: Only enabled for Clang. Enables code coverage reports. Detects which code gets run at runtime, the reports get generate in the intermediate folder of your project
- [Address Sanitizer](https://clang.llvm.org/docs/AddressSanitizer.html): Only enabled for Clang. Used to detect out of bounds reads/writes. Double frees, use after free.
- [Undefined Behavior Sanitizer](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html): Only enabled for Clang. Used to detect undefined behavior at runtime.
- [Fuzzy](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html): Only enabled for Clang. Used for fuzzing projects

Some Examples:
```sh
# Builds regina project and its dependencies in debug mode using msvc compiler
py _rex.py build -project=regina -config=debug -compiler=msvc

# Cleans all regina and its depedencies' intermediate files and then performs a build afterwards
py _rex.py build -project=regina -config=debug -compiler=msvc -clean
```

### Post Build
the sharpmake scripts for all rex related projects launch the [`post_build.py`](../../../source/post_build.py) script found at the source root.
This is for internal use only.

This script launches clang-tidy and clang-format if clang tools are enabled. Because clang-tidy is run using clang, the post build is only enabled when compiling with clang

After which it launches a script with the same name but located at the source root of the project. This is to allow project specific post build scripts to run.

## Testing
Rex Engine supports many different kind of tests for optimal testing which can all be fired from the root script

The tests are split into 4 different categories.

### Code Analysis
Code analysis testing has to do with any testing that can be done by inspecting the code without actually running it.

We currently support 2 different kind of code analysis testing

any code analyis job is starting by specifying `code-analysis` in the root script.

#### include-what-you-use
flag: `-iwyu`

A tool providing directly hooked into the compiler to scan for includes that aren't needed and could be replaced with a forward declaration or removed all together.

#### clang-tidy
flag: `-clang_tidy`

A static analyser directly hooked into the compiler to scan for possible design problems, readability issues or bugs. None of the checks in here will auto fix themselves and all warnings are treated as error.

### Runtime Flags
All runtime testing supports different flags for specifying additional runtime checks.

#### Address Sanitizer
flag: `-enable-asan`

Address sanitizer is a flag added to the compiler to add extra code with memory access instructions. This is useful to track down memory issues you might not even know you have. With this flag, unit tests will be run with asan enabled, tracking down if you have any memory bugs in your code.
#### Undefined Behavior Sanitizer
flag: `-enable-ubsan`

Undefined behavior sanitizer is a similar flag as address sanitizer but instead looking for memory bugs, it looks for undefined behavior in your code. with this flag, unit tests will be run with ubsan enabled, tracking down if you have any undefined behavior in your code. 
#### Code Coverage
flag: `-enable-coverage`

Code coverage is a good way to verify all your code is executed and you don't have any deadcode anywhere in your codebase. With a big framework it becomes tricky to spot which code is still active and which code can be removed, code coverage is implemented to resolve and quickly find dead code in your code base.
With this flag, unit tests will run with coverage enabled. A coverage html report is auto generated after each run allowing you to inspect which code has been executed and which code hasn't.

### Unit Tests
Unit tests are for testing if API, either used correctly or incorrectly, returning an expected result. All tests need to be deterministic as an expected result is always checked with the actual reset.

Unit tests are run by using `unit-test` in the root script.

Unit tests can also be added to the visual studio solution (or any supported IDE) by using `-enable-unit-tests` in the `generate` command.

### Auto Tests
Auto tests are for testing the runtime of a process. The goal of an auto test is not to expect a result, although this is possible, but it's main purpose is to make sure all systems can happily work together without crashing the game and ideally without causing any bugs.

Auto tests are run by using `auto-test` in the root script.

### Fuzzy Tests
Fuzzy Testing is a special kind of testing where the program will generate a new buffer with random length and random data to your entry point over and over again. It's up to you to then cast this data into some result and run it on your code, checking if you're can handle random (and wrong input). it's highly recommended to enable this with asan and ubsan enabled as well, checking if you're code doesn't run into any memory or undefined issues.
With this flag enabled, you'll run the fuzzy tests for the Rex Engine.

Fuzzy tests are run by using `fuzzy-test` in the root script

Some Examples:
```sh
# This will run include-what-you-use on the codebase
py _rex.py code-analysis -iwyu

# This will run clang-tidy on the codebase
py _rex.py code-analysis -clang-tidy

# This will run unit tests with asan enabled
py _rex.py unit-test -enable-asan

# This will run the auto tests with asan and ubsan enabled
py _rex.py auto-test -enable-asan -enable-ubsan

# This will run fuzzy tests
py _rex.py fuzzy-test

```