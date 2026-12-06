# This is the general purpose python file
# This file is meant to be used by developers of rex engine.
# Running this file is the interface on how developers interact rex engine toolchain
# This file allows you to setup, generate, build, run and test the engine.

# The rex workflow is the following:
#                              +--> Run
# Setup -> Generate -> Build --+
#                              +--> Test

# All scripts of the pipeline run in a python virtual environment in the root of the repository (.venv).
# Setup creates it and installs rexpy (the regis python package) in it, together with everything regis depends on.
# Rexpy comes from one of 2 places:
# - When developing rex, the rexpy source code is part of the repository (pipeline/toolchain/rexpy).
#   It's installed in editable mode, so changes to its source code are picked up without installing it again.
# - Projects that are exported from rex (eg. rex standard library) don't have the rexpy source code.
#   They install the released version of rexpy that's specified in pipeline/config/dependencies.json.
#
# This script itself only uses the python standard library, so it can be run with any python (eg. 'py _rex.py setup').
# The scripts it launches always run with the python of the virtual environment.

import os
import argparse
import sys
import subprocess
import json
import hashlib
import shutil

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
export_script_path = os.path.join(scripts_path, 'export.py')

local_rexpy_path = os.path.join(root, 'pipeline', 'toolchain', 'rexpy')
dependencies_path = os.path.join(root, 'pipeline', 'config', 'dependencies.json')

venv_path = os.path.join(root, '.venv')
venv_python_path = os.path.join(venv_path, 'Scripts', 'python.exe') if os.name == 'nt' else os.path.join(venv_path, 'bin', 'python')
# Written once rexpy is installed in the virtual environment. It describes what was installed,
# so the install is skipped when nothing changed (setup runs after every pull, through the post-merge hook).
venv_install_stamp_path = os.path.join(venv_path, 'rex_install.json')

def _should_use_local_rexpy():
  """Rexpy is used from source if its source code is part of this repository."""
  return os.path.isfile(os.path.join(local_rexpy_path, 'regis', '__init__.py'))

def _required_rexpy_version():
  """The version of rexpy to install, when it's not used from source."""
  if not os.path.isfile(dependencies_path):
    return None

  with open(dependencies_path) as f:
    return json.load(f).get('rexpy')

def _rexpy_install_args():
  """The arguments to pass to 'pip install' to install rexpy. None if it's unknown what to install."""
  if _should_use_local_rexpy():
    return ['--editable', local_rexpy_path]

  version = _required_rexpy_version()
  if not version:
    return None

  return [f'regis=={version}']

def _expected_install_stamp():
  """What the install stamp looks like when the right rexpy is installed. None if it's unknown what to install."""
  install_args = _rexpy_install_args()
  if install_args is None:
    return None

  stamp = { 'install_args': install_args }
  if _should_use_local_rexpy():
    # The dependencies of rexpy are listed in its pyproject.toml, they need to be installed again when it changes.
    with open(os.path.join(local_rexpy_path, 'pyproject.toml'), 'rb') as f:
      stamp['pyproject_hash'] = hashlib.sha256(f.read()).hexdigest()

  return stamp

def _load_install_stamp():
  if not os.path.isfile(venv_install_stamp_path):
    return None

  try:
    with open(venv_install_stamp_path) as f:
      return json.load(f)
  except (OSError, ValueError):
    return None

def _venv_base_python_dir():
  """The folder of the python the virtual environment was created with, as stored in its pyvenv.cfg"""
  config_path = os.path.join(venv_path, 'pyvenv.cfg')
  if not os.path.isfile(config_path):
    return None

  with open(config_path) as f:
    for line in f:
      key, separator, value = line.partition('=')
      if separator and key.strip() == 'home':
        return value.strip()

  return None

def _venv_exists():
  """The virtual environment exists and the python it was created with is still installed.
  When that python is uninstalled (eg. after upgrading python), the virtual environment doesn't work anymore."""
  base_python_dir = _venv_base_python_dir()
  return os.path.isfile(venv_python_path) and base_python_dir is not None and os.path.isdir(base_python_dir)

def _running_in_venv():
  """This script is run with the python of the virtual environment (eg. from an activated terminal or an IDE)."""
  return os.path.normcase(os.path.realpath(sys.prefix)) == os.path.normcase(os.path.realpath(venv_path))

def _is_rexpy_installed():
  """The virtual environment exists and the right version of rexpy is installed in it."""
  expected_stamp = _expected_install_stamp()
  return _venv_exists() and expected_stamp is not None and _load_install_stamp() == expected_stamp

def _create_venv():
  """Create the virtual environment, replacing it if it no longer works."""
  if os.path.exists(venv_path):
    # Windows can't delete the python executable of the virtual environment while it's running.
    if _running_in_venv():
      print(f'Error: the python virtual environment at "{venv_path}" is broken, but it can\'t be recreated while running from it.')
      print('Run the setup with a python that\'s not part of the virtual environment, eg. "py _rex.py setup".')
      return 1

    print(f'The python virtual environment at "{venv_path}" doesn\'t work anymore (the python it was created with is no longer installed), recreating it.')
    shutil.rmtree(venv_path)

  print(f'Creating python virtual environment at "{venv_path}"')
  return subprocess.call([sys.executable, '-m', 'venv', venv_path])

def _install_rexpy():
  """Install rexpy and everything it depends on in the virtual environment, unless it's already installed."""
  expected_stamp = _expected_install_stamp()
  if expected_stamp is None:
    print(f'Error: no rexpy version specified in "{dependencies_path}" and rexpy source not found at "{local_rexpy_path}".')
    return 1

  if _load_install_stamp() == expected_stamp:
    return 0

  if _should_use_local_rexpy():
    print(f'Installing rexpy from source at "{local_rexpy_path}" in the python virtual environment.')
  else:
    print(f'Installing rexpy {_required_rexpy_version()} in the python virtual environment.')

  # Remove the stamp first, so a failed install is retried by the next setup
  if os.path.isfile(venv_install_stamp_path):
    os.remove(venv_install_stamp_path)

  res = subprocess.call([venv_python_path, '-m', 'pip', 'install', '--disable-pip-version-check'] + expected_stamp['install_args'])
  if res != 0:
    return res

  with open(venv_install_stamp_path, 'w') as f:
    json.dump(expected_stamp, f, indent=2)

  return 0


def _run_script(scriptPath : str, args : list[str]):
  """Run the script if it exists. Warn if it doesn't."""
  abs_path = os.path.abspath(scriptPath)

  # to avoid human error during development, we check if the path actually exists.
  # If not, this usually means the user is not running from the root directory of rex.
  if not os.path.exists(abs_path):
    print(f'Error: script path "{abs_path}" doesn\'t exist.')
    print(f'This is possible if you\'re not running from the root of the repository')
    print(f'You\'re current working directory is: "{os.getcwd()}"')
    return 999

  # Scripts always run with the python of the virtual environment,
  # as that's where the setup installed regis and everything it depends on.
  script_args = []
  script_args.append(venv_python_path)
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
  """Create the python virtual environment and install rexpy in it if needed. Execute the internal setup script afterwards."""
  # The internal setup script uses regis, so the virtual environment
  # with regis installed in it needs to exist before it can run.
  if not _venv_exists():
    res = _create_venv()
    if res != 0:
      print(f'Error: failed to create the python virtual environment. Error: {res}')
      return res

  res = _install_rexpy()
  if res != 0:
    print(f'Error: failed to install rexpy. Error: {res}')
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

def _exec_export(argsToPassOn : str):
  """Execute the internal export script"""
  return _run_script(export_script_path, argsToPassOn)

def main():
  # look into sub parsers
  parser = argparse.ArgumentParser()
  parser.add_argument("-version", help="Display the version of the rex engine and exit", action="store_true")
  command_subparser = parser.add_subparsers(dest='command')

  command_subparser.add_parser('setup', help='Perform the setup of the rex engine', add_help=False)

  # Exporting only exists in the rex repository itself, not in projects exported from it.
  can_export = os.path.isfile(export_script_path)
  rexpy_installed = _is_rexpy_installed()

  if not rexpy_installed:
    # No need to warn when running the setup, it's what fixes this
    if sys.argv[1:2] != ['setup']:
      print('Warning: the python virtual environment isn\'t set up or rexpy in it is out of date. Only setup is possible, run "py _rex.py setup".')
  else:
    command_subparser.add_parser("validate", help="Validate the setup of rex.", add_help=False)
    command_subparser.add_parser("generate", help="Generate the solution of rex engine", add_help=False)
    command_subparser.add_parser("build", help="Build the rex engine", add_help=False)
    command_subparser.add_parser("launch", help="Launch a previously build project with the engine.", add_help=False)
    command_subparser.add_parser("unit-test", help="Run unit tests on the engine and projects.", add_help=False)
    command_subparser.add_parser("auto-test", help="Run auto tests on the engine and projects.", add_help=False)
    command_subparser.add_parser("fuzzy-test", help="Run fuzzy tests on the engine and projects.", add_help=False)
    command_subparser.add_parser("code-analysis", help="Run code analysis on the engine and projects.", add_help=False)
    if can_export:
      command_subparser.add_parser("export", help="Export a project that's also released standalone (rexpy, sharpmake, ninja, rex_std) to its standalone repository. Use -list to list them.", add_help=False)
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

    if can_export:
      if args.command == 'export':
        res = _exec_export(unknown_args)

  sys.exit(res)

if __name__ == "__main__":
  main()
