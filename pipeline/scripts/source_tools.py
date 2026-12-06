# This script builds the tools that Rex keeps in source form (eg. ninja and sharpmake).
# Which tools these are is described by the "build_from_source" entries in pipeline/config/export.json.
# The setup script calls this after the compilers and libraries are installed,
# as building some of these tools (eg. ninja) requires a C++ compiler.
#
# The paths of the built executables are added to the tool paths cache (~/.rex/tools/tool_paths.json),
# the same cache that is used for tools that are downloaded, so the rest of the pipeline
# doesn't need to know if a tool was downloaded or built from source.
#
# Projects exported from Rex (eg. rex_std) don't have export.json,
# their tools are downloaded like any other tool. In that case this script doesn't do anything.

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
export_config_filepath = os.path.join(root, 'pipeline', 'config', 'export.json')

def _exe_extension():
  return '.exe' if regis.util.is_windows() else ''

def source_tools():
  """Return the tools that need to be built from source, keyed by name."""
  # Projects exported from Rex don't have an export config, they don't build any tools from source
  # therefore we can't enforce that an export file exists
  config = regis.rex_json.load_file(export_config_filepath, default={})
  tools = {}
  for name, project in config.get('projects', {}).items():
    if 'build_from_source' not in project:
      continue
    if not os.path.isdir(os.path.normpath(os.path.join(root, project['path']))):
      regis.diagnostics.log_warn(f'{name} should be built from source, but its source is not found at "{project["path"]}"')
      continue
    tools[name] = project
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
  """Environment that has the C++ compiler installed by the setup in its path."""
  env = _build_env()
  if not regis.util.is_windows():
    return env

  # The tool and lib paths caches only exist once setup installed tools and libs
  tool_paths = regis.rex_json.load_file(tool_paths_filepath, default={})
  lib_paths = regis.rex_json.load_file(lib_paths_filepath, default={})
  compiler = tool_paths.get('msvc_compiler_path', '')
  if not compiler or not os.path.isfile(compiler):
    regis.diagnostics.log_err('msvc compiler not found, it is needed to build tools from source. Please run the setup.')
    return None

  env['PATH'] = os.path.dirname(compiler) + os.pathsep + env.get('PATH', '')
  env['INCLUDE'] = ';'.join(lib_paths.get('msvc_includes', []) + lib_paths.get('windows_sdk_includes', []))
  env['LIB'] = ';'.join(lib_paths.get('msvc_libs', []) + lib_paths.get('windows_sdk_lib', []))
  return env

def _run(cmd : list[str], cwd : str, env : dict):
  regis.diagnostics.log_info(f'running: {" ".join(cmd)}')
  proc = subprocess.run(cmd, cwd=cwd, env=env)
  return proc.returncode

###############################################################################
# ninja
###############################################################################

def _ninja_build_dir(name : str):
  return os.path.join(source_builds_dir, name)

def _ninja_output(name : str, project : dict):
  return os.path.join(_ninja_build_dir(name), project['build_from_source']['executable'] + _exe_extension())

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

def _build_ninja(name : str, project : dict):
  source_dir = os.path.normpath(os.path.join(root, project['path']))
  build_dir = _ninja_build_dir(name)
  os.makedirs(build_dir, exist_ok=True)

  env = _compiler_env()
  if env is None:
    return None

  output = _ninja_output(name, project)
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

def _ninja_release_files(name : str, project : dict):
  output = _ninja_output(name, project)
  return os.path.dirname(output), [os.path.basename(output)]

###############################################################################
# sharpmake
###############################################################################

def _sharpmake_output_dir(name : str):
  # Like ninja, sharpmake's binaries end up in the intermediate directory, outside of its source folder.
  # Sharpmake's own project files still put their intermediate files (obj) in its "tmp" folder.
  return os.path.join(source_builds_dir, name)

def _sharpmake_output(name : str, project : dict):
  return os.path.join(_sharpmake_output_dir(name), project['build_from_source']['executable'] + _exe_extension())

def _build_sharpmake(name : str, project : dict):
  build_settings = project['build_from_source']
  dotnet = shutil.which('dotnet')
  if not dotnet:
    regis.diagnostics.log_err(f'"dotnet" not found. The .NET SDK is required to build {name} from source. Please install it from https://dotnet.microsoft.com/download')
    return None

  source_dir = os.path.normpath(os.path.join(root, project['path']))
  output_dir = _sharpmake_output_dir(name)
  # -o overrides the output path in sharpmake's project files, for every project that's built.
  cmd = [dotnet, 'build', build_settings['project'], '-nologo', '-verbosity:minimal', '-c', build_settings['configuration'], '-f', build_settings['framework'], '-o', output_dir]
  result = _run(cmd, cwd=source_dir, env=_build_env())

  output = _sharpmake_output(name, project)
  if result != 0 or not os.path.isfile(output):
    regis.diagnostics.log_err(f'failed to build {name} from source')
    return None

  return output

def _sharpmake_release_files(name : str, project : dict):
  output_dir = _sharpmake_output_dir(name)
  files = []
  for dirpath, dirnames, filenames in os.walk(output_dir):
    for filename in filenames:
      files.append(os.path.relpath(os.path.join(dirpath, filename), output_dir).replace('\\', '/'))
  return output_dir, files

###############################################################################
# interface
###############################################################################

# kind -> (build function, release files function, expected output function)
_builders = {
  'ninja': (_build_ninja, _ninja_release_files, _ninja_output),
  'sharpmake': (_build_sharpmake, _sharpmake_release_files, _sharpmake_output),
}

def _builder(project : dict):
  kind = project['build_from_source']['kind']
  if kind not in _builders:
    raise ValueError(f'unknown kind of tool to build from source: "{kind}"')
  return _builders[kind]

def build(name : str):
  """Build a single tool from source. Returns the path to the executable or None on failure."""
  tools = source_tools()
  if name not in tools:
    regis.diagnostics.log_err(f'"{name}" is not a tool that is built from source')
    return None

  project = tools[name]
  with regis.task_raii_printing.TaskRaiiPrint(f'building {name} from source'):
    build_func, _, _ = _builder(project)
    return build_func(name, project)

def release_files(name : str):
  """Build a tool from source and return the files that make up a release of it, as (root dir, [files relative to root dir])"""
  if build(name) is None:
    return None, []

  project = source_tools()[name]
  _, release_files_func, _ = _builder(project)
  return release_files_func(name, project)

def install():
  """Build all the tools from source and cache their paths. Returns True on success."""
  tools = source_tools()
  if len(tools) == 0:
    return True

  with regis.task_raii_printing.TaskRaiiPrint('building tools from source'):
    tool_paths = regis.rex_json.load_file(tool_paths_filepath, default={})
    success = True
    for name, project in tools.items():
      path = build(name)
      if path is None:
        success = False
        continue

      regis.diagnostics.log_info(f'{name} built from source: {path}')
      tool_paths[project['build_from_source']['config_name']] = path

    os.makedirs(os.path.dirname(tool_paths_filepath), exist_ok=True)
    regis.rex_json.save_file(tool_paths_filepath, tool_paths)
    return success

def query():
  """Check if all tools that need to be built from source are built. Returns True if they are."""
  tools = source_tools()
  tool_paths = regis.rex_json.load_file(tool_paths_filepath, default={})
  res = True
  for name, project in tools.items():
    config_name = project['build_from_source']['config_name']
    path = tool_paths.get(config_name, '')
    _, _, output_func = _builder(project)
    expected_path = output_func(name, project)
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
