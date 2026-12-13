# Shared code for the git hooks in this folder.
# Setup copies this file into .git/hooks together with the hooks.
# Python always looks for imports next to the script it runs, so every hook can simply 'import hook_utils'.

import os
import sys
import subprocess

def run_in_venv():
  """Make sure this hook runs with the python of the virtual environment in the root of the repository (.venv).
  That's where setup installs regis and everything it depends on.
  Git runs hooks with the first python it finds, so if that's a different one, the hook is started again with the right one.
  Call this before importing regis."""
  # Git runs hooks from the root of the working tree.
  venv_path = os.path.join(os.getcwd(), '.venv')
  if os.path.normcase(os.path.realpath(sys.prefix)) == os.path.normcase(os.path.realpath(venv_path)):
    return

  venv_python_path = os.path.join(venv_path, 'Scripts', 'python.exe') if os.name == 'nt' else os.path.join(venv_path, 'bin', 'python')
  if not os.path.isfile(venv_python_path):
    print(f'warning: no python virtual environment found at "{venv_path}", run "py _rex.py setup" to create it.')
    return

  sys.exit(subprocess.call([venv_python_path] + sys.argv))
