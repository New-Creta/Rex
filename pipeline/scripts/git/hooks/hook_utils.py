# Shared code for the git hooks in this folder.
# Setup copies this file into .git/hooks together with the hooks.
# Python always looks for imports next to the script it runs, so every hook can simply 'import hook_utils'.

import os
import sys

def use_local_rexpy():
  """Make regis importable from the rexpy source code in this repository (pipeline/toolchain/rexpy), if it's there.
  Otherwise the installed version of regis is used.
  Call this before importing regis."""
  # Git runs hooks from the root of the working tree.
  local_rexpy_path = os.path.join(os.getcwd(), 'pipeline', 'toolchain', 'rexpy')
  if os.path.isdir(os.path.join(local_rexpy_path, 'regis')):
    sys.path.insert(0, local_rexpy_path)
