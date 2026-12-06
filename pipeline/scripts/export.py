# This script exports projects whose source code lives inside the Rex repository
# but that are also released as a standalone repository (eg. rexpy, sharpmake, ninja, rex_std).
# These projects are described in pipeline/config/export.json.
#
# While developing Rex, every one of these projects is used from source.
# Exporting creates a commit (and optionally a tag) in the standalone repository
# that contains the project as it is in Rex, stamped with the Rex version.
# Projects that depend on other exported projects get the released versions of those, not their source.
#
# Nothing is ever pushed unless -push is passed explicitly.
# Standalone repositories are cloned into ~/.rex/export/<project>.

import os
import sys
import re
import json
import shutil
import fnmatch
import zipfile
import argparse
import subprocess

import regis.util
import regis.rex_json
import regis.diagnostics

import source_tools

root = regis.util.find_root()
settings = regis.rex_json.load_file(os.path.join(root, regis.util.SettingsPathFromRoot))
intermediate_dir = os.path.join(root, settings['intermediate_folder'])
export_dir = os.path.join(intermediate_dir, 'export')
config_filepath = os.path.join(root, 'pipeline', 'config', 'export.json')
version_filepath = os.path.join(root, 'rex.version')

# Files generated on export for projects that use the Rex build system.
generated_required_tools_file = 'pipeline/config/required_tools.json'
generated_dependencies_file = 'pipeline/config/dependencies.json'

class ExportError(Exception):
  pass

###############################################################################
# helpers
###############################################################################

def _load_config():
  if not os.path.isfile(config_filepath):
    raise ExportError(f'export config not found at "{config_filepath}"')

  with open(config_filepath) as f:
    return json.load(f)

def _get_project(config : dict, name : str):
  projects = config['projects']
  if name not in projects:
    raise ExportError(f'unknown project "{name}". Known projects: {", ".join(projects.keys())}')
  return projects[name]

def _rex_version():
  with open(version_filepath) as f:
    return f.readline().strip()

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

def _uncommitted_changes(paths : list[str]):
  output = _git(['status', '--porcelain', '--'] + paths, cwd=root)
  return [line for line in output.splitlines() if line.strip()]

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

def _deployed_tool_entry(dependency_name : str, dependency : dict, version : str):
  if 'deployed_tool' not in dependency:
    raise ExportError(f'project "{dependency_name}" is used as a tool dependency, but has no "deployed_tool" entry')

  entry = {}
  for key, value in dependency['deployed_tool'].items():
    # only {version} is filled in here, the other placeholders are filled in by regis when downloading
    entry[key] = value.replace('{version}', version) if isinstance(value, str) else value
  return entry

def _generate_build_system_files(config : dict, project : dict, version : str):
  """Generate the files that make a project use released versions of its dependencies."""
  generated = {}

  # The required tools are the ones from Rex, plus the deployed versions of the tools that rex builds from source
  required_tools = regis.rex_json.load_file(os.path.join(root, 'pipeline', 'config', 'required_tools.json'))
  dependencies = {}
  for dependency_name in project.get('dependencies', []):
    dependency = _get_project(config, dependency_name)
    dependencies[dependency_name] = version
    if 'build_from_source' in dependency:
      required_tools[dependency_name] = _deployed_tool_entry(dependency_name, dependency, version)

  generated[generated_required_tools_file] = json.dumps(required_tools, indent=2) + '\n'
  generated[generated_dependencies_file] = json.dumps(dependencies, indent=2) + '\n'
  return generated

def _apply_version_stamps(repo : str, project : dict, version : str):
  for stamp in project.get('version_stamps', []):
    path = os.path.join(repo, stamp['file'])
    with open(path, 'r', newline='') as f:
      content = f.read()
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
  deployed = project['deployed_tool']
  artifacts_dir = os.path.join(export_dir, 'artifacts', f'v{version}')
  os.makedirs(artifacts_dir, exist_ok=True)

  files_root, files = source_tools.release_files(name)
  if files_root is None:
    raise ExportError(f'failed to build {name} from source, can\'t create its release archive')

  # regis extracts the archive in its tools directory and looks for the executable in "<path>/"
  # so every file is put under that folder in the archive
  zip_path = os.path.join(artifacts_dir, f'{archive["archive_name"]}.zip')
  with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED) as zip:
    for file in files:
      zip.write(os.path.join(files_root, file), f'{deployed["path"]}/{file}')

  # regis downloads archives in parts (<name>.zip.001, <name>.zip.002, ..) and concatenates them
  if archive['num_zip_files'] != 1:
    raise ExportError('only single part release archives are supported at the moment')
  part_path = f'{zip_path}.001'
  if os.path.exists(part_path):
    os.remove(part_path)
  os.rename(zip_path, part_path)
  return part_path

def _write_export(repo : str, project : dict, files : dict[str, str], generated : dict[str, str], version : str):
  """Replace the content of the standalone repository with the exported files and stage the result."""
  # Untracked and ignored files in the export repository are left alone.
  for file in _git(['ls-files', '-z'], cwd=repo).split('\0'):
    if file and os.path.isfile(os.path.join(repo, file)):
      os.remove(os.path.join(repo, file))

  for dst, src in files.items():
    dst_path = os.path.join(repo, dst)
    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    shutil.copyfile(src, dst_path)

  exported_files = list(files.keys())
  for file, content in generated.items():
    dst_path = os.path.join(repo, file)
    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    with open(dst_path, 'w', newline='\n') as f:
      f.write(content)
    if file not in exported_files:
      exported_files.append(file)

  _apply_version_stamps(repo, project, version)

  # stage everything: deletions, and every exported file, even if it's matched by a .gitignore
  _git(['add', '--all'], cwd=repo)
  _git_add_files(repo, exported_files)

def export(name : str, version : str, remote : str, allow_dirty : bool, tag : bool, push : bool):
  config = _load_config()
  project = _get_project(config, name)
  version = version or _rex_version()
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

  # Other projects can live inside the build system folder (eg. pipeline/toolchain), their changes don't affect this export.
  other_projects = [f':(exclude){other["path"]}' for other_name, other in config['projects'].items() if other_name != name]
  changes = _uncommitted_changes([project['path']] + (['_rex.py', 'pipeline'] + other_projects if uses_build_system else []))
  if changes:
    if not allow_dirty:
      regis.diagnostics.log_err(f'{name} has uncommitted changes in Rex:')
      for change in changes:
        regis.diagnostics.log_err(f'  {change}')
      raise ExportError('commit the changes first, or pass -allow-dirty to export them anyway')
    regis.diagnostics.log_warn(f'exporting {name} with uncommitted changes')

  repo = _prepare_export_repo(name, project, remote)

  tag_name = f'v{version}'
  if tag and _git(['tag', '--list', tag_name], cwd=repo).strip():
    raise ExportError(f'tag {tag_name} already exists in the {name} repository. Bump rex.version or pass -version.')

  generated = _generate_build_system_files(config, project, version) if uses_build_system else {}
  try:
    _write_export(repo, project, files, generated, version)
  except Exception:
    # leave the export repository as we found it
    _git(['reset', '-q', '--hard', 'HEAD'], cwd=repo, check=False)
    _git(['clean', '-q', '-fd'], cwd=repo, check=False)
    raise

  rex_commit = _git(['rev-parse', '--short', 'HEAD'], cwd=root).strip()
  dirty_suffix = ' (with uncommitted changes)' if changes else ''
  has_changes = subprocess.run(['git', 'diff', '--cached', '--quiet'], cwd=repo).returncode != 0
  if has_changes:
    message = f'Release v{version}\n\nExported from Rex {rex_commit}{dirty_suffix}.'
    _git(['commit', '-q', '-m', message], cwd=repo)
    regis.diagnostics.log_info(f'created commit in {repo}')
  else:
    regis.diagnostics.log_info(f'{name} is already up to date in {repo}, no commit created')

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
    regis.diagnostics.log_info(f'projects that depend on {name} download it from: {project["deployed_tool"]["url"].replace("{version}", version)}')

  return 0

###############################################################################
# list
###############################################################################

def list_projects():
  config = _load_config()
  version = _rex_version()
  for name, project in config['projects'].items():
    present = os.path.isdir(os.path.join(root, project['path']))
    status = 'present' if present else 'missing'
    deps = ', '.join(project.get('dependencies', [])) or '-'
    regis.diagnostics.log_no_color(f'{name:<10} v{version}  {project["path"]:<30} ({status})  depends on: {deps}  remote: {project["remote"]}')
  return 0

def main():
  parser = argparse.ArgumentParser(description='Export a project of Rex to its standalone repository (~/.rex/export/<project>).')
  parser.add_argument('project', nargs='?', help='name of the project to export, or "all"')
  parser.add_argument('-list', action='store_true', help='list the projects that can be exported and exit')
  parser.add_argument('-version', default=None, help='version to release, defaults to the version in rex.version')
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
