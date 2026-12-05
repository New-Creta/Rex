# This is the general purpose python file
# This file is meant to be used by developers of rex engine.
# Running this file is the interface on how developers interact rex engine toolchain
# This file allows you to setup, generate, build, run and test the engine.

# It's possible rexpy is not installed yet when this file executes
# Other than testing if its installed, we can't use regis at all in this script.

# The rex workflow is the following:
#                              +--> Run
# Setup -> Generate -> Build --+
#                              +--> Test

# Rexpy (the regis python package) comes from one of 2 places:
# - When developing rex, the rexpy source code is part of the repository (pipeline/toolchain/rexpy).
#   That source code is used directly, it's never installed. Only its dependencies are installed.
# - Projects that are exported from rex (eg. rex standard library) don't have the rexpy source code.
#   They install the released version of rexpy that's specified in pipeline/config/dependencies.json.

import os
import re
import argparse
import sys
import subprocess
import importlib.metadata
import json

# all scripts are located in ~/pipeline/scripts path.
# to make it easier to call these scripts wherever we need them
# we cache their paths here.
root = os.path.dirname(os.path.abspath(__file__))
scripts_path = os.path.join(root, 'pipeline', 'scripts')
setup_script_path = os.path.join(scripts_path, 'setup.py')
validate_script_path = os.path.join(scripts_path, 'validate.py')
generate_script_path = os.path.join(scripts_path, 'generate.py')
build_script_path = os.path.join(scripts_path, 'build.py')
launch_script_path = os.path.join(scripts_path, 'launch.py')
unit_test_script_path = os.path.join(scripts_path, 'unit_test.py')
auto_test_script_path = os.path.join(scripts_path, 'auto_test.py')
fuzzy_test_script_path = os.path.join(scripts_path, 'fuzzy_test.py')
code_analysis_script_path = os.path.join(scripts_path, 'code_analysis.py')
components_script_path = os.path.join(scripts_path, 'components.py')

local_rexpy_path = os.path.join(root, 'pipeline', 'toolchain', 'rexpy')
dependencies_path = os.path.join(root, 'pipeline', 'config', 'dependencies.json')

def _use_local_rexpy():
  """Rexpy is used from source if its source code is part of this repository."""
  return os.path.isfile(os.path.join(local_rexpy_path, 'regis', '__init__.py'))

if _use_local_rexpy():
  # Make sure regis is imported from source, both in this script and in all the scripts it launches.
  sys.path.insert(0, local_rexpy_path)
  python_path = os.environ.get('PYTHONPATH', '')
  os.environ['PYTHONPATH'] = local_rexpy_path if not python_path else f'{local_rexpy_path}{os.pathsep}{python_path}'

def _local_rexpy_requirements():
  """Return the python packages the local rexpy source depends on, as specified in its pyproject.toml"""
  pyproject_path = os.path.join(local_rexpy_path, 'pyproject.toml')
  try:
    import tomllib
    with open(pyproject_path, 'rb') as f:
      return tomllib.load(f)['project']['dependencies']
  except ImportError:
    # tomllib is only available from python 3.11. Fall back to a simple parse of the dependencies list
    with open(pyproject_path) as f:
      match = re.search(r'^dependencies\s*=\s*\[(.*?)\]', f.read(), re.MULTILINE | re.DOTALL)
    return re.findall(r'"([^"]+)"', match.group(1)) if match else []

def _requirement_name(requirement : str):
  return re.split(r'[<>=!~;\[\s]', requirement, maxsplit=1)[0]

def _required_rexpy_version():
  """The version of rexpy to install, when it's not used from source."""
  if not os.path.isfile(dependencies_path):
    return None

  with open(dependencies_path) as f:
    return json.load(f).get('rexpy')

def _is_distribution_installed(name : str):
  try:
    importlib.metadata.distribution(name)
    return True
  except importlib.metadata.PackageNotFoundError:
    return False

def _correct_regis_installed():
  """Verify if regis can be used. When using rexpy from source, this checks its dependencies are installed."""
  if _use_local_rexpy():
    return all(_is_distribution_installed(_requirement_name(req)) for req in _local_rexpy_requirements())

  try:
    return importlib.metadata.version('regis') == _required_rexpy_version()
  except importlib.metadata.PackageNotFoundError:
    return False

def _install_regis():
  """Install what's needed to use regis. No checking gets performed"""
  if _use_local_rexpy():
    requirements = _local_rexpy_requirements()
    print(f'Using rexpy from source at "{local_rexpy_path}", installing its dependencies.')
    # No --upgrade, so pip doesn't need to go online when the requirements are already met
    return subprocess.call([sys.executable, '-m', 'pip', 'install', '--disable-pip-version-check', '--quiet'] + requirements)

  version = _required_rexpy_version()
  if not version:
    print(f'Error: no rexpy version specified in "{dependencies_path}" and rexpy source not found at "{local_rexpy_path}".')
    return 1

  return subprocess.call([sys.executable, '-m', 'pip', 'install', '--upgrade', f'regis=={version}'])

rexpy_installed = _correct_regis_installed()

def _run_script(scriptPath : str, args : list[str]):
  """Run the script if it exists. Warn if it doesn't."""
  abs_path = os.path.abspath(scriptPath)

  # to avoid human error during development, we check if the path actually exists.
  # If not, this usually means the user is not running from the root directory of rex.
  if not os.path.exists(abs_path):
    print(f'Error: script path "{abs_path}" doesn\'t exist.')
    print(f'This is possible if you\'re not running from the root of the repository')
    print(f'You\'re current working directory is: "{os.getcwd()}"')
    return 1

  # Use the same python interpreter as the one running this script,
  # so the scripts use the packages that were installed by the setup.
  script_args = []
  script_args.append(sys.executable)
  script_args.append(scriptPath)
  script_args.extend(args)
  print(f'running: {" ".join(script_args)}')
  proc = subprocess.Popen(args=script_args)
  proc.wait()

  return proc.returncode

def _exec_version():
  """Load the engine version and display it"""
  # The version of the engine is stored in rex.version file
  # which is located at the root of the engine.
  # This is a convenient way to query the engine version
  # from various different points without having to hardcode
  # it every time.
  rex_version_filename = os.path.join(root, 'rex.version')
  with open(rex_version_filename) as f:
    version = f.readline()
    print(f'Rex Engine version: {version}')

def _exec_setup(argsToPassOn : list[str]):
  """Install regis if needed. Execute the internal setup script afterwards."""
  # As it's possible regis is not installed yet
  # We need to make sure we install it first.
  # After it's installed, we can call all other scripts
  # including the internal setup script.
  # When using rexpy from source, its dependencies are always checked by pip
  # in case they changed. pip doesn't do anything if they're already met.
  if _use_local_rexpy() or not _correct_regis_installed():
    res = _install_regis()
    if res != 0:
      print('Error: failed to install rexpy.')
      return res

  # Now that we have regis installed,
  # We call the internal setup scripts
  return _run_script(setup_script_path, argsToPassOn)

def _exec_validate(argsToPassOn : str):
  """Execute the internal validation script"""
  return _run_script(validate_script_path, argsToPassOn)

def _exec_generate(argsToPassOn : str):
  """Execute the internal generate script"""
  return _run_script(generate_script_path, argsToPassOn)

def _exec_build(argsToPassOn : str):
  """Execute the internal build script"""
  return _run_script(build_script_path, argsToPassOn)

def _exec_launch(argsToPassOn : str):
  """Execute the internal launch script"""
  return _run_script(launch_script_path, argsToPassOn)

def _exec_unit_tests(argsToPassOn : str):
  """Execute the internal unit test script"""
  return _run_script(unit_test_script_path, argsToPassOn)

def _exec_auto_tests(argsToPassOn : str):
  """Execute the internal auto test script"""
  return _run_script(auto_test_script_path, argsToPassOn)

def _exec_fuzzy_tests(argsToPassOn : str):
  """Execute the internal fuzzy test script"""
  return _run_script(fuzzy_test_script_path, argsToPassOn)

def _exec_code_analysis(argsToPassOn : str):
  """Execute the internal code analysis script"""
  return _run_script(code_analysis_script_path, argsToPassOn)

def _exec_components(action : str, argsToPassOn : list[str]):
  """Execute the internal components script"""
  return _run_script(components_script_path, [action] + argsToPassOn)

def main():
  # look into sub parsers
  parser = argparse.ArgumentParser()
  parser.add_argument("-version", help="Display the version of the rex engine and exit", action="store_true")
  command_subparser = parser.add_subparsers(dest='command')

  command_subparser.add_parser('setup', help='Perform the setup of the rex engine', add_help=False)

  # Components only exist in the rex repository itself, not in projects exported from it.
  has_components = os.path.isfile(components_script_path)

  if not rexpy_installed:
    print("Warning: rexpy not installed. Only setup is possible.")
  else:
    command_subparser.add_parser("validate", help="Validate the setup of rex.", add_help=False)
    command_subparser.add_parser("generate", help="Generate the solution of rex engine", add_help=False)
    command_subparser.add_parser("build", help="Build the rex engine", add_help=False)
    command_subparser.add_parser("launch", help="Launch a previous build project with the engine.", add_help=False)
    command_subparser.add_parser("unit-test", help="Run unit tests on the engine and projects.", add_help=False)
    command_subparser.add_parser("auto-test", help="Run auto tests on the engine and projects.", add_help=False)
    command_subparser.add_parser("fuzzy-test", help="Run fuzzy tests on the engine and projects.", add_help=False)
    command_subparser.add_parser("code-analysis", help="Run code analysis on the engine and projects.", add_help=False)
    if has_components:
      command_subparser.add_parser("components", help="List the components of rex that are also released standalone (rexpy, sharpmake, ninja, rex_std).", add_help=False)
      command_subparser.add_parser("export", help="Export a component to its standalone repository.", add_help=False)
      command_subparser.add_parser("import", help="Import a component from its standalone repository.", add_help=False)

  args, unknown_args = parser.parse_known_args()

  # If only 1 argument is provided (the path to the module)
  # Print the arguments of this script (in essence, display how it should be used)
  # And then exit.
  # This is similar as passing in -h or --help to this script
  if len(sys.argv) == 1:
    parser.print_help()
    exit(0)

  if args.version:
    _exec_version()
    exit(0)

  res = 0
  if args.command == 'setup':
    res = _exec_setup(unknown_args)

  if rexpy_installed:
    if args.command == 'validate':
      res = _exec_validate(unknown_args)

    if args.command == 'generate':
      res = _exec_generate(unknown_args)

    if args.command == 'build':
      res = _exec_build(unknown_args)

    if args.command == 'launch':
      res = _exec_launch(unknown_args)

    if args.command == 'unit-test':
      res = _exec_unit_tests(unknown_args)

    if args.command == 'auto-test':
      res = _exec_auto_tests(unknown_args)

    if args.command == 'fuzzy-test':
      res = _exec_fuzzy_tests(unknown_args)

    if args.command == 'code-analysis':
      res = _exec_code_analysis(unknown_args)

    if has_components:
      if args.command == 'components':
        res = _exec_components('list', unknown_args)

      if args.command == 'export':
        res = _exec_components('export', unknown_args)

      if args.command == 'import':
        res = _exec_components('import', unknown_args)

  sys.exit(res)

if __name__ == "__main__":
  main()
