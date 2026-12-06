# This script exports projects whose source code lives inside the Rex repository
# but that are also released as a standalone repository (eg. rexpy, sharpmake, ninja, rex_std).
# These projects are described in pipeline/config/export.json.
#
# While developing Rex, every one of these projects is used from source.
# Exporting creates a commit (and optionally a tag) in the standalone repository
# that contains the project as it is in Rex, stamped with the version that's released.
#
# Versions: every project is released as <rex major>.<rex minor>.<patch>, where the patch is counted per project:
# one higher than the highest v<rex major>.<rex minor>.<patch> tag in its standalone repository (or 1 if there isn't one).
#
# Projects that depend on other exported projects (eg. rex_std depends on rexpy, ninja and sharpmake) use released versions of them.
# Which versions is the responsibility of the project itself (eg. rex_std's own pipeline/config/required_tools.json),
# export never changes them. Instead, projects can list tests (command lines) in export.json: after exporting, these run in a fresh
# checkout of the export, using only the project's own dependencies. If they fail, nothing is pushed.
#
# Nothing is ever pushed unless -push is passed explicitly.
# Standalone repositories are cloned into ~/.rex/export/<project>.

import os
import sys
import re
import shutil
import fnmatch
import zipfile
import argparse
import subprocess

import regis.util
import regis.rex_json
import regis.diagnostics

import build_toolchain

root = regis.util.find_root()
settings = regis.rex_json.load_file(os.path.join(root, regis.util.SettingsPathFromRoot))
intermediate_dir = os.path.join(root, settings['intermediate_folder'])
export_dir = os.path.join(intermediate_dir, 'export')
config_filepath = os.path.join(root, 'pipeline', 'config', 'export.json')
version_filepath = os.path.join(root, 'rex.version')
tests_dir = os.path.join(export_dir, 'tests')

class ExportError(Exception):
  pass

###############################################################################
# helpers
###############################################################################

def _load_config():
  config = regis.rex_json.load_file(config_filepath, default=None)
  if config is None:
    raise ExportError(f'export config not found at "{config_filepath}"')
  # rex_json logs the parse error and returns an empty dict when the file isn't valid json
  if 'projects' not in config:
    raise ExportError(f'export config at "{config_filepath}" is invalid, it needs a "projects" entry')
  return config

def _get_project(config : dict, name : str):
  projects = config['projects']
  if name not in projects:
    raise ExportError(f'unknown project "{name}". Known projects: {", ".join(projects.keys())}')
  return projects[name]

def _rex_major_minor():
  """The major and minor version of Rex, eg. '0.1' for rex.version 0.1.0. Rex's own patch isn't used by exported projects."""
  with open(version_filepath) as f:
    version = f.readline().strip()

  parts = version.split('.')
  if len(parts) < 2 or not parts[0].isdigit() or not parts[1].isdigit():
    raise ExportError(f'"{version}" in {version_filepath} is not a valid version, expected <major>.<minor>.<patch>')
  return f'{parts[0]}.{parts[1]}'

def _next_version(repo : str):
  """The next version to release from the export repository: <rex major>.<rex minor>.<highest patch + 1>"""
  major_minor = _rex_major_minor()
  highest_patch = 0
  for tag in _git(['tag', '--list', f'v{major_minor}.*'], cwd=repo).splitlines():
    match = re.fullmatch(rf'v{re.escape(major_minor)}\.(\d+)', tag.strip())
    if match:
      highest_patch = max(highest_patch, int(match.group(1)))
  return f'{major_minor}.{highest_patch + 1}'

def _git(args : list[str], cwd : str, check = True, capture = True):
  """Run git and return its stdout as text."""
  proc = subprocess.run(['git'] + args, cwd=cwd, capture_output=capture)
  if check and proc.returncode != 0:
    stderr = proc.stderr.decode('utf-8', errors='replace') if capture else ''
    raise ExportError(f'git {" ".join(args)} failed (in "{cwd}"):\n{stderr}')
  return proc.stdout.decode('utf-8', errors='replace') if capture else ''

def _git_add_files(repo : str, files : list[str]):
  """Stage the given files, even if they're matched by a .gitignore. Files are relative to the repository."""
  if len(files) == 0:
    return

  # The list can be very long, so pass it through stdin instead of the command line
  pathspec = '\0'.join(files).encode('utf-8')
  proc = subprocess.run(['git', 'add', '--force', '--pathspec-from-file=-', '--pathspec-file-nul'], cwd=repo, input=pathspec, capture_output=True)
  if proc.returncode != 0:
    raise ExportError(f'git add failed (in "{repo}"):\n{proc.stderr.decode("utf-8", errors="replace")}')

def _matches_any(path : str, patterns : list[str]):
  for pattern in patterns:
    if pattern.endswith('/**'):
      if path.startswith(pattern[:-2]):
        return True
    elif fnmatch.fnmatchcase(path, pattern):
      return True
  return False

def _tracked_files(path_in_rex : str):
  """All files tracked by Rex under the given path, relative to that path."""
  output = _git(['ls-files', '-z', '--', path_in_rex], cwd=root)
  prefix = path_in_rex.rstrip('/') + '/'
  files = []
  for file in output.split('\0'):
    if not file:
      continue
    # deleted but not yet staged files are still listed by ls-files
    if not os.path.isfile(os.path.join(root, file)):
      continue
    files.append(file[len(prefix):] if file.startswith(prefix) else file)
  return files

def _build_system_files(config : dict):
  """The shared Rex build system files, relative to the Rex root."""
  build_system = config['build_system']
  files = _tracked_files('.')
  return [f for f in files if _matches_any(f, build_system['files']) and not _matches_any(f, build_system['exclude'])]

def _check_uncommitted_changes(name : str, project : dict, config : dict, allow_dirty : bool):
  """Make sure what's exported is committed in Rex, so every export can be traced back to a Rex commit.
  Returns True if there are uncommitted changes (only possible with allow_dirty), raises an ExportError otherwise.

  The export commit says which Rex commit it was exported from. If the exported files have changes that aren't
  committed in Rex, that's not the full story anymore: the export contains changes that can't be found in Rex's history.
  So by default those changes stop the export, -allow-dirty exports them anyway (and the export commit mentions it)."""

  # The paths whose changes end up in the export, as git pathspecs (relative to the Rex root):
  # - the project itself, always
  # - for projects that use the build system, also _rex.py and the pipeline folder, as those are exported with it.
  #   This is broader than the build system files in export.json (eg. pipeline/config/toolchain.json isn't exported),
  #   but it's a simple, safe approximation: it can only stop an export too often, never let a change slip through.
  paths = [project['path']]
  if project.get('uses_build_system', False):
    paths += ['_rex.py', 'pipeline']
    # Other exported projects live inside the pipeline folder too (eg. pipeline/toolchain/ninja).
    # They're never part of this export, so their changes are excluded with git's ':(exclude)<path>' pathspec magic.
    paths += [f':(exclude){other["path"]}' for other_name, other in config['projects'].items() if other_name != name]

  # 'git status --porcelain' prints one line per changed file under those paths ("XY <path>", X = staged, Y = not staged),
  # covering modified, added, deleted and untracked files. No output means everything under them is committed.
  output = _git(['status', '--porcelain', '--'] + paths, cwd=root)
  changes = [line for line in output.splitlines() if line.strip()]
  if len(changes) == 0:
    return False

  if not allow_dirty:
    regis.diagnostics.log_err(f'{name} has uncommitted changes in Rex:')
    for change in changes:
      regis.diagnostics.log_err(f'  {change}')
    raise ExportError('commit the changes first, or pass -allow-dirty to export them anyway')

  regis.diagnostics.log_warn(f'exporting {name} with uncommitted changes')
  return True

def _prepare_export_repo(name : str, project : dict, remote : str):
  """Make sure ~/.rex/export/<name> is a clone of the standalone repository, up to date with the remote branch."""
  repo = os.path.join(export_dir, name)
  branch = project['branch']

  if not os.path.isdir(os.path.join(repo, '.git')):
    if os.path.exists(repo):
      raise ExportError(f'"{repo}" exists but is not a git repository. Please remove it.')
    os.makedirs(export_dir, exist_ok=True)
    regis.diagnostics.log_info(f'cloning {remote} ({branch}) into {repo}')
    _git(['clone', '--branch', branch, remote, repo], cwd=export_dir, capture=False)
    return repo

  current_remote = _git(['remote', 'get-url', 'origin'], cwd=repo).strip()
  if os.path.normcase(os.path.abspath(current_remote)) != os.path.normcase(os.path.abspath(remote)) and current_remote != remote:
    regis.diagnostics.log_warn(f'export repository for {name} points to "{current_remote}" instead of "{remote}". Updating the remote url.')
    _git(['remote', 'set-url', 'origin', remote], cwd=repo)

  if _git(['status', '--porcelain'], cwd=repo).strip():
    raise ExportError(f'export repository "{repo}" has uncommitted changes. Commit, stash or delete them first.')

  regis.diagnostics.log_info(f'updating {repo}')
  _git(['fetch', '--tags', 'origin'], cwd=repo, capture=False)
  _git(['checkout', branch], cwd=repo)

  # If the export repo is behind the remote, fast forward.
  # If it's ahead (previous exports that weren't pushed yet), keep those commits.
  remote_branch = f'origin/{branch}'
  if _git(['rev-parse', '--verify', '--quiet', remote_branch], cwd=repo, check=False).strip():
    proc = subprocess.run(['git', 'merge', '--ff-only', remote_branch], cwd=repo, capture_output=True)
    if proc.returncode != 0:
      raise ExportError(f'export repository "{repo}" has diverged from {remote_branch}. Please resolve this manually.')
  return repo

###############################################################################
# export
###############################################################################

def _check_source_tool(name : str, project : dict):
  """Make sure a project and the tool it's built as (see toolchain.json) agree with each other.
  Building a tool from source and exporting it are configured separately, so they can drift apart."""
  tool = build_toolchain.load_tools().get(name)
  if tool is None:
    if 'release_archive' in project:
      raise ExportError(f'{name} has a release archive, but it isn\'t a tool that\'s built from source. Add it to {build_toolchain.config_filepath}')
    return

  if os.path.normpath(tool['path']) != os.path.normpath(project['path']):
    raise ExportError(f'{name} is at "{project["path"]}" in {config_filepath}, but at "{tool["path"]}" in {build_toolchain.config_filepath}')

def _apply_version_stamps(repo : str, project : dict, version : str):
  """Write the version that's being released into the project's own files, in the export repository.

  Some projects store their version in a file that tools outside of Rex read. Eg. rexpy's pyproject.toml has a
  'version = "..."' line, which is the version pip and PyPI see when the package is built and uploaded.
  In Rex, those files keep whatever version they have (it's never used, Rex uses the project from source).
  Only the exported copy is changed, so releasing a project never changes files in Rex.

  The files to change are listed per project in export.json, as 'version_stamps'. Every stamp has:
  - file:    the file to change, relative to the root of the project (= the root of the export repository)
  - regex:   a python regular expression that finds the version in that file, eg. '(?m)^version = "[^"]*"'
             ((?m) makes ^ match at the start of every line, instead of only at the start of the file)
  - replace: what every match is replaced with, '{version}' is replaced with the version being released,
             eg. 'version = "{version}"'. It's used as a python regex replacement, so '\\1' etc. refer to groups of the regex.

  A stamp that matches nothing is an error, rather than silently releasing the file with the wrong version.
  That happens when the file changed its layout (eg. the version line moved or was renamed) and the stamp needs updating."""
  for stamp in project.get('version_stamps', []):
    path = os.path.join(repo, stamp['file'])

    # newline='' keeps the line endings of the file as they are (eg. CRLF stays CRLF),
    # so the stamp only changes the version and not every line of the file.
    with open(path, 'r', newline='') as f:
      content = f.read()

    # Every match is replaced. subn also returns how many replacements were made, to detect stamps that matched nothing.
    new_content, count = re.subn(stamp['regex'], stamp['replace'].replace('{version}', version), content)
    if count == 0:
      raise ExportError(f'version stamp "{stamp["regex"]}" did not match anything in {stamp["file"]}')

    with open(path, 'w', newline='') as f:
      f.write(new_content)

def _create_release_archive(name : str, project : dict, version : str):
  """Build the project from source and zip it in the format regis expects when downloading tools."""
  if 'release_archive' not in project:
    return None

  archive = project['release_archive']
  artifacts_dir = os.path.join(export_dir, 'artifacts', f'v{version}')
  os.makedirs(artifacts_dir, exist_ok=True)

  files_root, files = build_toolchain.release_files(name)
  if files_root is None:
    raise ExportError(f'failed to build {name} from source, can\'t create its release archive')

  # regis extracts the archive in its tools directory and looks for the executable in the "path" of the tool's
  # entry in required_tools.json. Every file is put under that folder in the archive, so that path needs to match it.
  zip_path = os.path.join(artifacts_dir, f'{archive["archive_name"]}.zip')
  with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED) as zip:
    for file in files:
      zip.write(os.path.join(files_root, file), f'{archive["folder"]}/{file}')

  # regis downloads archives in parts (<name>.zip.001, <name>.zip.002, ..) and concatenates them
  if archive['num_zip_files'] != 1:
    raise ExportError('only single part release archives are supported at the moment')
  part_path = f'{zip_path}.001'
  if os.path.exists(part_path):
    os.remove(part_path)
  os.rename(zip_path, part_path)
  return part_path

def _write_export(repo : str, project : dict, files : dict[str, str], version : str):
  """Replace the content of the standalone repository with the exported files and stage the result."""
  # Untracked and ignored files in the export repository are left alone.
  for file in _git(['ls-files', '-z'], cwd=repo).split('\0'):
    if file and os.path.isfile(os.path.join(repo, file)):
      os.remove(os.path.join(repo, file))

  for dst, src in files.items():
    dst_path = os.path.join(repo, dst)
    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    shutil.copyfile(src, dst_path)

  _apply_version_stamps(repo, project, version)

  # stage everything: deletions, and every exported file, even if it's matched by a .gitignore
  _git(['add', '--all'], cwd=repo)
  _git_add_files(repo, list(files.keys()))

def _test_export(name : str, project : dict, repo : str):
  """Run the project's tests (see 'tests' in export.json) on the commit that was just created in the export repository.

  In short: this copies the commit to a separate folder (.rex/export/tests/<name>) and runs the tests there.
  It's done with git rather than a plain copy of the export repository, and with more steps than a fresh clone, because of 2 goals:
  1. Only what's in the commit is tested. The export repository can contain files that aren't part of the commit
     (ignored files, leftovers of earlier exports). Tests could pass because of those, while someone cloning the
     released repository doesn't have them. Checking out the commit with git puts exactly its files on disk.
  2. The project's setup is reused between exports. Eg. rex_std's setup downloads compilers, the Windows SDK, ... into
     .rex and creates a .venv, which takes a long time. So the test folder isn't deleted and recreated on every export,
     it's updated to the new commit, keeping the ignored files the setup created.

  Not done with 'git worktree' (which checks out a commit of the same repository in another folder, without a clone):
  a worktree shares its hooks with the export repository, so the project's setup would install its hooks there,
  and they'd run whenever export commits in it."""
  commands = project.get('tests', [])
  if len(commands) == 0:
    return

  test_repo = os.path.join(tests_dir, name)

  # 'HEAD' is the commit that's checked out in the export repository: the export commit that was just created.
  # rev-parse turns that name into the commit's id. The commands below run in the test repository, where 'HEAD' means
  # something else, the id tells it exactly which commit to test.
  commit = _git(['rev-parse', 'HEAD'], cwd=repo).strip()

  # Hooks are disabled for the git commands that update the test repository, by pointing git to a hooks folder that doesn't exist.
  # Because the test repository is reused (goal 2), it has the project's own hooks installed by its setup from a previous run.
  # Its post-checkout hook would run the setup and generate on checkout, before the tests start and outside of their error handling.
  # The tests run those themselves.
  no_hooks = ['-c', f'core.hooksPath={os.path.join(test_repo, ".git", "no_hooks")}']

  # Only the first time: clone the export repository (a local path works as a remote, just like a url).
  # --no-checkout because the right commit is checked out below anyway.
  if not os.path.isdir(os.path.join(test_repo, '.git')):
    os.makedirs(tests_dir, exist_ok=True)
    _git(no_hooks + ['clone', '--no-checkout', repo, test_repo], cwd=tests_dir)

  # The export repository is 'origin' of the test repository. When the test repository is reused, it doesn't have
  # the new export commit yet, it only exists in the export repository. Fetching copies it in.
  _git(no_hooks + ['fetch', '-q', 'origin'], cwd=test_repo)

  # Put exactly the files of the export commit on disk (goal 1).
  # --detach: check out the commit itself, not a branch. The test repository only needs "the commit to test", no branch to keep up to date.
  # --force: overwrite changes the previous test run made to files that are part of the commit, so the tests start from the committed version.
  _git(no_hooks + ['checkout', '-q', '--force', '--detach', commit], cwd=test_repo)

  # Delete files that aren't part of the commit and aren't ignored (-f: force, -d: folders too). Eg. files a previous test run created,
  # or files of a previous export that were removed since (goal 1).
  # Ignored files are kept on purpose (that would need -x): that's what keeps the .rex tools and .venv of the setup (goal 2).
  # clean never runs hooks, so no_hooks isn't needed.
  _git(['clean', '-q', '-fd'], cwd=test_repo)

  # Every test is a command line, run in the root of the test checkout exactly like it would be typed in a terminal.
  # Rex's own python virtual environment is removed from the environment, so the export only uses its own (eg. 'py' would otherwise pick Rex's).
  env = _environment_without_rex_venv()
  for command in commands:
    regis.diagnostics.log_info(f'testing the export of {name}: {command} (in {test_repo})')
    result = subprocess.run(command, shell=True, cwd=test_repo, env=env).returncode
    if result != 0:
      raise ExportError(f'testing the export of {name} failed at "{command}" (in {test_repo}). Nothing was tagged or pushed.\n'
                        f'If it needs newer versions of its dependencies, release those first and update the versions in {name} itself.')
  regis.diagnostics.log_info(f'the export of {name} passed its tests')

def _environment_without_rex_venv():
  """The current environment, minus Rex's python virtual environment (as set by activating it)."""
  env = os.environ.copy()
  env.pop('VIRTUAL_ENV', None)
  rex_venv = os.path.normcase(os.path.join(root, '.venv'))
  paths = env.get('PATH', '').split(os.pathsep)
  env['PATH'] = os.pathsep.join(p for p in paths if not os.path.normcase(os.path.abspath(p)).startswith(rex_venv)) if paths != [''] else ''
  return env

def export(name : str, version : str, remote : str, allow_dirty : bool, tag : bool, push : bool):
  config = _load_config()
  project = _get_project(config, name)
  remote = remote or project['remote']
  uses_build_system = project.get('uses_build_system', False)

  # Gather the files to export, relative to the root of the standalone repository.
  # source path in rex, keyed by destination path in the standalone repository
  files : dict[str, str] = {}
  if uses_build_system:
    for file in _build_system_files(config):
      files[file] = os.path.join(root, file)

  # files of the project itself always win over the build system files
  for file in _tracked_files(project['path']):
    files[file] = os.path.join(root, project['path'], file)

  if len(files) == 0:
    raise ExportError(f'no files found for project "{name}" at "{project["path"]}"')

  # Checked before anything is written, so a misconfiguration doesn't leave a half finished export behind
  _check_source_tool(name, project)

  has_uncommitted_changes = _check_uncommitted_changes(name, project, config, allow_dirty)

  repo = _prepare_export_repo(name, project, remote)

  # The version depends on the tags in the standalone repository, so it's only known once it's up to date
  version = version or _next_version(repo)
  tag_name = f'v{version}'
  if tag and _git(['tag', '--list', tag_name], cwd=repo).strip():
    raise ExportError(f'tag {tag_name} already exists in the {name} repository. Pass a different -version.')

  try:
    _write_export(repo, project, files, version)
  except Exception:
    # leave the export repository as we found it
    _git(['reset', '-q', '--hard', 'HEAD'], cwd=repo, check=False)
    _git(['clean', '-q', '-fd'], cwd=repo, check=False)
    raise

  rex_commit = _git(['rev-parse', '--short', 'HEAD'], cwd=root).strip()
  dirty_suffix = ' (with uncommitted changes)' if has_uncommitted_changes else ''
  has_changes = subprocess.run(['git', 'diff', '--cached', '--quiet'], cwd=repo).returncode != 0
  if has_changes:
    message = f'Release v{version}\n\nExported from Rex {rex_commit}{dirty_suffix}.'
    _git(['commit', '-q', '-m', message], cwd=repo)
    regis.diagnostics.log_info(f'created commit in {repo}')
  else:
    regis.diagnostics.log_info(f'{name} is already up to date in {repo}, no commit created')

  # Tested before tagging and pushing, so a failing export is never released.
  # The commit stays in the export repository (unpushed), so it can be investigated.
  _test_export(name, project, repo)

  if tag:
    _git(['tag', '-a', tag_name, '-m', f'{name} {tag_name} (Rex {rex_commit})'], cwd=repo)
    regis.diagnostics.log_info(f'created tag {tag_name}')

  archive = _create_release_archive(name, project, version)
  if archive:
    regis.diagnostics.log_info(f'release archive: {archive}')

  branch = project['branch']
  if push:
    _git(['push', 'origin', branch], cwd=repo, capture=False)
    if tag:
      _git(['push', 'origin', tag_name], cwd=repo, capture=False)
    regis.diagnostics.log_info(f'pushed {name} to {remote}')
  else:
    regis.diagnostics.log_info(f'export of {name} {tag_name} is ready in {repo}')
    regis.diagnostics.log_info(f'review it, then publish it with: git -C "{repo}" push origin {branch}' + (f' {tag_name}' if tag else ''))

  if archive:
    regis.diagnostics.log_info(f'attach "{os.path.basename(archive)}" to the {tag_name} release of {remote}')

  return 0

###############################################################################
# list
###############################################################################

def list_projects():
  config = _load_config()
  for name, project in config['projects'].items():
    present = os.path.isdir(os.path.join(root, project['path']))
    status = 'present' if present else 'missing'
    tests = 'true' if project.get('tests', []) else 'false'
    regis.diagnostics.log_no_color(f'{name:<10} {project["path"]:<30} ({status})  tests: {tests}  remote: {project["remote"]}')
  return 0

def main():
  parser = argparse.ArgumentParser(description='Export a project of Rex to its standalone repository (~/.rex/export/<project>).')
  parser.add_argument('project', nargs='?', help='name of the project to export, or "all"')
  parser.add_argument('-list', action='store_true', help='list the projects that can be exported and exit')
  parser.add_argument('-version', default=None, help='version to release, defaults to <rex major>.<rex minor>.<next patch of the project>')
  parser.add_argument('-remote', default=None, help='url or path of the standalone repository, defaults to the one in export.json')
  parser.add_argument('-allow-dirty', action='store_true', help='export even if the project has uncommitted changes in Rex')
  parser.add_argument('-tag', action='store_true', help='tag the export commit with v<version>')
  parser.add_argument('-push', action='store_true', help='push the export commit (and tag) to the remote')

  args = parser.parse_args()

  try:
    if args.list:
      return list_projects()

    if not args.project:
      parser.error('the name of the project to export (or "all") is required, use -list to see the projects that can be exported')

    names = list(_load_config()['projects'].keys()) if args.project == 'all' else [args.project]
    if args.remote and len(names) > 1:
      raise ExportError('-remote can only be used when exporting a single project')
    for name in names:
      export(name, args.version, args.remote, args.allow_dirty, args.tag, args.push)
    return 0

  except ExportError as ex:
    regis.diagnostics.log_err(str(ex))
    return 1

if __name__ == '__main__':
  sys.exit(main())
