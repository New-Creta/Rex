# This script builds the tools that Rex keeps in source form (eg. ninja and sharpmake).
# Which tools these are is described in pipeline/config/source_tools.json.
# The setup script calls this after the compilers and libraries are installed,
# as building some of these tools (eg. ninja) requires a C++ compiler.
#
# The paths of the built executables are added to the tool paths cache (~/.rex/tools/tool_paths.json),
# the same cache that is used for tools that are downloaded, so the rest of the pipeline
# doesn't need to know if a tool was downloaded or built from source.

import os
import sys
import shutil
import argparse
import subprocess

import regis.util
import regis.rex_json
import regis.diagnostics
import regis.task_raii_printing

root = regis.util.find_root()
settings = regis.rex_json.load_file(os.path.join(root, regis.util.SettingsPathFromRoot))
intermediate_dir = os.path.join(root, settings['intermediate_folder'])
tools_install_dir = os.path.join(intermediate_dir, settings['tools_folder'])
libs_install_dir = os.path.join(intermediate_dir, settings['libs_folder'])
tool_paths_filepath = os.path.join(tools_install_dir, 'tool_paths.json')
lib_paths_filepath = os.path.join(libs_install_dir, 'lib_paths.json')
source_builds_dir = os.path.join(tools_install_dir, 'from_source')
config_filepath = os.path.join(root, 'pipeline', 'config', 'source_tools.json')

def _exe_extension():
  return '.exe' if regis.util.is_windows() else ''

def source_tools():
  """Return the tools that need to be built from source, keyed by name."""
  # Projects exported from Rex don't have this config as they don't build any tools from source
  config = regis.rex_json.load_file(config_filepath, default={})
  tools = {}
  for name, tool in config.get('tools', {}).items():
    if not os.path.isdir(os.path.normpath(os.path.join(root, tool['path']))):
      regis.diagnostics.log_warn(f'{name} should be built from source, but its source is not found at "{tool["path"]}"')
      continue
    tools[name] = tool
  return tools

def _build_env():
  env = os.environ.copy()

  # Some shells disable looking for executables in the current directory.
  # Ninja's bootstrap relies on it, so make sure it's enabled for the processes we launch.
  for key in list(env.keys()):
    if key.lower() == 'nodefaultcurrentdirectoryinexepath':
      del env[key]

  return env

def _compiler_env():
  """Environment that has the C++ compiler installed by the setup in its path.

  Tools like ninja are built by their own build scripts (eg. ninja's configure.py), which simply run 'cl' by name.
  They expect to be run from a "Developer Command Prompt" for Visual Studio, where vcvarsall.bat has set up
  the environment variables the compiler and linker need. This recreates the part of that environment
  those build scripts rely on, using the compiler and libraries the setup installed, instead of
  requiring a developer command prompt.
  See https://learn.microsoft.com/en-us/cpp/build/building-on-the-command-line"""
  env = _build_env()

  # Other platforms use the compiler that's on the PATH, which needs no extra environment variables.
  if not regis.util.is_windows():
    return env

  # The tool and lib paths caches only exist once setup installed tools and libs
  tool_paths = regis.rex_json.load_file(tool_paths_filepath, default={})
  lib_paths = regis.rex_json.load_file(lib_paths_filepath, default={})
  compiler = tool_paths.get('msvc_compiler_path', '')
  if not compiler or not os.path.isfile(compiler):
    regis.diagnostics.log_err('msvc compiler not found, it is needed to build tools from source. Please run the setup.')
    return None

  # PATH: lets the build scripts find 'cl' by name.
  # The linker (link.exe) lives in the same folder as cl.exe (eg. VC/Tools/MSVC/<version>/bin/Hostx64/x64),
  # and cl.exe starts it itself when linking, so this one folder covers both.
  env['PATH'] = os.path.dirname(compiler) + os.pathsep + env.get('PATH', '')

  # INCLUDE: the folders the compiler searches for headers included with <...>, after the ones passed with /I.
  # This is documented behaviour of cl.exe: https://learn.microsoft.com/en-us/cpp/build/reference/cl-environment-variables
  # It needs both the MSVC headers (C++ standard library) and the Windows SDK headers
  # (ucrt for the C runtime, um/shared for the Windows API), as copied into the libs folder by the setup.
  # Like PATH, it's a ';' separated list.
  env['INCLUDE'] = ';'.join(lib_paths.get('msvc_includes', []) + lib_paths.get('windows_sdk_includes', []))

  # LIB: the folders the linker searches for libraries (eg. kernel32.lib, the C runtime), after the ones passed with /LIBPATH.
  # This is documented behaviour of link.exe, see "LINK environment variables" in https://learn.microsoft.com/en-us/cpp/build/reference/linking?view=msvc-180#link-environment-variables
  # Like INCLUDE, it needs the libraries of both MSVC and the Windows SDK, for the x64 architecture.
  env['LIB'] = ';'.join(lib_paths.get('msvc_libs', []) + lib_paths.get('windows_sdk_lib', []))

  # vcvarsall.bat also sets LIBPATH (used to resolve #using and WinRT metadata) and the Windows SDK tools
  # (eg. rc.exe, mt.exe) in PATH. The tools built from source don't need them, so they're not set here.
  return env

def _run(cmd : list[str], cwd : str, env : dict):
  regis.diagnostics.log_info(f'running: {" ".join(cmd)}')
  proc = subprocess.run(cmd, cwd=cwd, env=env)
  return proc.returncode

###############################################################################
# kind: ninja_bootstrap
# Ninja's own bootstrap procedure (configure.py --bootstrap). This is specific to ninja,
# no other tool builds this way.
###############################################################################

def _ninja_bootstrap_build_dir(name : str):
  return os.path.join(source_builds_dir, name)

def _ninja_bootstrap_output(name : str, tool : dict):
  return os.path.join(_ninja_bootstrap_build_dir(name), tool['executable'] + _exe_extension())

def _ninja_configured_source_dir(build_dir : str):
  """The source directory the build directory was configured for, as written in its build.ninja by configure.py"""
  build_file = os.path.join(build_dir, 'build.ninja')
  if not os.path.isfile(build_file):
    return None
  with open(build_file) as f:
    for line in f:
      if line.startswith('root = '):
        return line[len('root = '):].strip()
  return None

def _build_ninja_bootstrap(name : str, tool : dict):
  source_dir = os.path.normpath(os.path.join(root, tool['path']))
  build_dir = _ninja_bootstrap_build_dir(name)
  os.makedirs(build_dir, exist_ok=True)

  env = _compiler_env()
  if env is None:
    return None

  output = _ninja_bootstrap_output(name, tool)
  bootstrap_exe = os.path.join(build_dir, f'ninja.bootstrap{_exe_extension()}')
  # The build directory is shared between branches, if the source moved (eg. a branch with a different layout), configure again.
  configured_source_dir = _ninja_configured_source_dir(build_dir)
  same_source_dir = configured_source_dir is not None and os.path.normcase(os.path.abspath(configured_source_dir)) == os.path.normcase(source_dir)
  if os.path.isfile(bootstrap_exe) and same_source_dir:
    # We've bootstrapped before, so do an incremental build with the bootstrap binary.
    # Ninja can't rebuild itself with the executable that's being rebuilt on Windows, that's why the bootstrap binary is used.
    result = _run([bootstrap_exe, os.path.basename(output)], cwd=build_dir, env=env)
  else:
    # configure.py supports out of source builds, it builds in the current working directory
    result = _run([sys.executable, os.path.join(source_dir, 'configure.py'), '--bootstrap'], cwd=build_dir, env=env)

  if result != 0 or not os.path.isfile(output):
    regis.diagnostics.log_err(f'failed to build {name} from source')
    return None

  return output

def _ninja_bootstrap_release_files(name : str, tool : dict):
  output = _ninja_bootstrap_output(name, tool)
  return os.path.dirname(output), [os.path.basename(output)]

###############################################################################
# kind: dotnet
# Builds a .NET project with 'dotnet build' (eg. sharpmake).
# Settings: 'project' (the project file, relative to the tool's path), 'configuration' and 'framework'.
###############################################################################

def _dotnet_output_dir(name : str):
  # The binaries end up in the intermediate directory, outside of the tool's source folder.
  # Intermediate files (obj) still go wherever the tool's project files put them (eg. sharpmake's "tmp" folder).
  return os.path.join(source_builds_dir, name)

def _dotnet_output(name : str, tool : dict):
  return os.path.join(_dotnet_output_dir(name), tool['executable'] + _exe_extension())

def _build_dotnet(name : str, tool : dict):
  dotnet = shutil.which('dotnet')
  if not dotnet:
    regis.diagnostics.log_err(f'"dotnet" not found. The .NET SDK is required to build {name} from source. Please install it from https://dotnet.microsoft.com/download')
    return None

  source_dir = os.path.normpath(os.path.join(root, tool['path']))
  output_dir = _dotnet_output_dir(name)
  # -o overrides the output path in the tool's project files, for every project that's built.
  cmd = [dotnet, 'build', tool['project'], '-nologo', '-verbosity:minimal', '-c', tool['configuration'], '-f', tool['framework'], '-o', output_dir]
  result = _run(cmd, cwd=source_dir, env=_build_env())

  output = _dotnet_output(name, tool)
  if result != 0 or not os.path.isfile(output):
    regis.diagnostics.log_err(f'failed to build {name} from source')
    return None

  return output

def _dotnet_release_files(name : str, tool : dict):
  # A .NET tool needs all of its output (dlls, configs, ..), not just the executable
  output_dir = _dotnet_output_dir(name)
  files = []
  for dirpath, dirnames, filenames in os.walk(output_dir):
    for filename in filenames:
      files.append(os.path.relpath(os.path.join(dirpath, filename), output_dir).replace('\\', '/'))
  return output_dir, files

###############################################################################
# interface
###############################################################################

# A tool's 'kind' in source_tools.json is how it's built, not what it is.
# kind -> (build function, release files function, expected output function)
_builders = {
  'ninja_bootstrap': (_build_ninja_bootstrap, _ninja_bootstrap_release_files, _ninja_bootstrap_output),
  'dotnet': (_build_dotnet, _dotnet_release_files, _dotnet_output),
}

def _builder(tool : dict):
  kind = tool['kind']
  if kind not in _builders:
    raise ValueError(f'unknown kind of tool to build from source: "{kind}"')
  return _builders[kind]

def build(name : str):
  """Build a single tool from source. Returns the path to the executable or None on failure."""
  tools = source_tools()
  if name not in tools:
    regis.diagnostics.log_err(f'"{name}" is not a tool that is built from source')
    return None

  tool = tools[name]
  with regis.task_raii_printing.TaskRaiiPrint(f'building {name} from source'):
    build_func, _, _ = _builder(tool)
    return build_func(name, tool)

def release_files(name : str):
  """Build a tool from source and return the files that make up a release of it, as (root dir, [files relative to root dir])"""
  if build(name) is None:
    return None, []

  tool = source_tools()[name]
  _, release_files_func, _ = _builder(tool)
  return release_files_func(name, tool)

def install():
  """Build all the tools from source and cache their paths. Returns True on success."""
  tools = source_tools()
  if len(tools) == 0:
    return True

  with regis.task_raii_printing.TaskRaiiPrint('building tools from source'):
    tool_paths = regis.rex_json.load_file(tool_paths_filepath, default={})
    success = True
    for name, tool in tools.items():
      path = build(name)
      if path is None:
        success = False
        continue

      regis.diagnostics.log_info(f'{name} built from source: {path}')
      tool_paths[tool['config_name']] = path

    os.makedirs(os.path.dirname(tool_paths_filepath), exist_ok=True)
    regis.rex_json.save_file(tool_paths_filepath, tool_paths)
    return success

def query():
  """Check if all tools that need to be built from source are built. Returns True if they are."""
  tools = source_tools()
  tool_paths = regis.rex_json.load_file(tool_paths_filepath, default={})
  res = True
  for name, tool in tools.items():
    config_name = tool['config_name']
    path = tool_paths.get(config_name, '')
    _, _, output_func = _builder(tool)
    expected_path = output_func(name, tool)
    built_from_source = path != '' and os.path.normcase(os.path.abspath(path)) == os.path.normcase(os.path.abspath(expected_path))
    if built_from_source and os.path.isfile(path):
      regis.diagnostics.log_no_color(f'{name} built from source at {path}')
    else:
      regis.diagnostics.log_err(f'{name} is not built from source yet')
      res = False
  return res

if __name__ == '__main__':
  parser = argparse.ArgumentParser(description='Build the tools Rex uses from source')
  parser.add_argument('tools', nargs='*', help='tools to build, builds all of them if none are given')
  args = parser.parse_args()

  if len(args.tools) == 0:
    sys.exit(0 if install() else 1)

  for tool in args.tools:
    if build(tool) is None:
      sys.exit(1)
  sys.exit(0)
