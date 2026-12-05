# This script manages the components of Rex.
# A component is a project whose source code lives inside the Rex repository
# but that is also released as a standalone repository (eg. rexpy, sharpmake, ninja, rex_std).
# Components are described in pipeline/config/components.json.
#
# While developing Rex, every component is used from source.
# This script moves code between Rex and the standalone repositories:
#
# - export: create a commit (and optionally a tag) in the standalone repository
#           that contains the component as it is in Rex, stamped with the Rex version.
#           Components that depend on other components get the released versions of those,
#           not their source.
# - import: copy the content of the standalone repository back into Rex.
#           Use this to bring in changes that were made in the standalone repository
#           (eg. after merging upstream changes into the ninja or sharpmake forks).
#
# Nothing is ever pushed unless -push is passed explicitly.
# Standalone repositories are cloned into ~/.rex/export/<component>.

import os
import sys
import re
import io
import json
import shutil
import fnmatch
import tarfile
import zipfile
import argparse
import subprocess

import regis.util
import regis.rex_json
import regis.diagnostics

import source_tools

root = regis.util.find_root()
settings = regis.rex_json.load_file(os.path.join(root, regis.util.settingsPathFromRoot))
intermediate_dir = os.path.join(root, settings['intermediate_folder'])
export_dir = os.path.join(intermediate_dir, 'export')
components_filepath = os.path.join(root, 'pipeline', 'config', 'components.json')
version_filepath = os.path.join(root, 'rex.version')

# Files generated for components that use the Rex build system.
# They're created on export and must never be imported back into Rex.
generated_required_tools_file = 'pipeline/config/required_tools.json'
generated_dependencies_file = 'pipeline/config/dependencies.json'
generated_files = [generated_required_tools_file, generated_dependencies_file]

class ComponentError(Exception):
  pass

###############################################################################
# helpers
###############################################################################

def _load_components_config():
  if not os.path.isfile(components_filepath):
    raise ComponentError(f'components config not found at "{components_filepath}"')

  with open(components_filepath) as f:
    return json.load(f)

def _get_component(config : dict, name : str):
  components = config['components']
  if name not in components:
    raise ComponentError(f'unknown component "{name}". Known components: {", ".join(components.keys())}')
  return components[name]

def _rex_version():
  with open(version_filepath) as f:
    return f.readline().strip()

def _git(args : list[str], cwd : str, check = True, capture = True):
  """Run git and return its stdout as text."""
  proc = subprocess.run(['git'] + args, cwd=cwd, capture_output=capture)
  if check and proc.returncode != 0:
    stderr = proc.stderr.decode('utf-8', errors='replace') if capture else ''
    raise ComponentError(f'git {" ".join(args)} failed (in "{cwd}"):\n{stderr}')
  return proc.stdout.decode('utf-8', errors='replace') if capture else ''

def _git_bytes(args : list[str], cwd : str):
  proc = subprocess.run(['git'] + args, cwd=cwd, capture_output=True)
  if proc.returncode != 0:
    raise ComponentError(f'git {" ".join(args)} failed (in "{cwd}"):\n{proc.stderr.decode("utf-8", errors="replace")}')
  return proc.stdout

def _git_add_files(repo : str, files : list[str]):
  """Stage the given files, even if they're matched by a .gitignore. Files are relative to the repository."""
  if len(files) == 0:
    return

  # The list can be very long, so pass it through stdin instead of the command line
  pathspec = '\0'.join(files).encode('utf-8')
  proc = subprocess.run(['git', 'add', '--force', '--pathspec-from-file=-', '--pathspec-file-nul'], cwd=repo, input=pathspec, capture_output=True)
  if proc.returncode != 0:
    raise ComponentError(f'git add failed (in "{repo}"):\n{proc.stderr.decode("utf-8", errors="replace")}')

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

def _is_local_path(source : str):
  return os.path.isdir(source)

def _uncommitted_changes(paths : list[str]):
  output = _git(['status', '--porcelain', '--'] + paths, cwd=root)
  return [line for line in output.splitlines() if line.strip()]

def _prepare_export_repo(name : str, component : dict, remote : str):
  """Make sure ~/.rex/export/<name> is a clone of the standalone repository, up to date with the remote branch."""
  repo = os.path.join(export_dir, name)
  branch = component['branch']

  if not os.path.isdir(os.path.join(repo, '.git')):
    if os.path.exists(repo):
      raise ComponentError(f'"{repo}" exists but is not a git repository. Please remove it.')
    os.makedirs(export_dir, exist_ok=True)
    regis.diagnostics.log_info(f'cloning {remote} ({branch}) into {repo}')
    _git(['clone', '--branch', branch, remote, repo], cwd=export_dir, capture=False)
    return repo

  current_remote = _git(['remote', 'get-url', 'origin'], cwd=repo).strip()
  if os.path.normcase(os.path.abspath(current_remote)) != os.path.normcase(os.path.abspath(remote)) and current_remote != remote:
    regis.diagnostics.log_warn(f'export repository for {name} points to "{current_remote}" instead of "{remote}". Updating the remote url.')
    _git(['remote', 'set-url', 'origin', remote], cwd=repo)

  if _git(['status', '--porcelain'], cwd=repo).strip():
    raise ComponentError(f'export repository "{repo}" has uncommitted changes. Commit, stash or delete them first.')

  regis.diagnostics.log_info(f'updating {repo}')
  _git(['fetch', '--tags', 'origin'], cwd=repo, capture=False)
  _git(['checkout', branch], cwd=repo)

  # If the export repo is behind the remote, fast forward.
  # If it's ahead (previous exports that weren't pushed yet), keep those commits.
  remote_branch = f'origin/{branch}'
  if _git(['rev-parse', '--verify', '--quiet', remote_branch], cwd=repo, check=False).strip():
    proc = subprocess.run(['git', 'merge', '--ff-only', remote_branch], cwd=repo, capture_output=True)
    if proc.returncode != 0:
      raise ComponentError(f'export repository "{repo}" has diverged from {remote_branch}. Please resolve this manually.')
  return repo

###############################################################################
# export
###############################################################################

def _deployed_tool_entry(dependency_name : str, dependency : dict, version : str):
  if 'deployed_tool' not in dependency:
    raise ComponentError(f'component "{dependency_name}" is used as a tool dependency, but has no "deployed_tool" entry')

  entry = {}
  for key, value in dependency['deployed_tool'].items():
    # only {version} is filled in here, the other placeholders are filled in by regis when downloading
    entry[key] = value.replace('{version}', version) if isinstance(value, str) else value
  return entry

def _generate_build_system_files(config : dict, component : dict, version : str):
  """Generate the files that make a component use released versions of its dependencies."""
  generated = {}

  # The required tools are the ones from Rex, plus the deployed versions of the tools that rex builds from source
  required_tools = regis.rex_json.load_file(os.path.join(root, 'pipeline', 'config', 'required_tools.json'))
  dependencies = {}
  for dependency_name in component.get('dependencies', []):
    dependency = _get_component(config, dependency_name)
    dependencies[dependency_name] = version
    if 'build_from_source' in dependency:
      required_tools[dependency_name] = _deployed_tool_entry(dependency_name, dependency, version)

  generated[generated_required_tools_file] = json.dumps(required_tools, indent=2) + '\n'
  generated[generated_dependencies_file] = json.dumps(dependencies, indent=2) + '\n'
  return generated

def _apply_version_stamps(repo : str, component : dict, version : str):
  for stamp in component.get('version_stamps', []):
    path = os.path.join(repo, stamp['file'])
    with open(path, 'r', newline='') as f:
      content = f.read()
    new_content, count = re.subn(stamp['regex'], stamp['replace'].replace('{version}', version), content)
    if count == 0:
      raise ComponentError(f'version stamp "{stamp["regex"]}" did not match anything in {stamp["file"]}')
    with open(path, 'w', newline='') as f:
      f.write(new_content)

def _create_release_archive(name : str, component : dict, version : str):
  """Build the component from source and zip it in the format regis expects when downloading tools."""
  if 'release_archive' not in component:
    return None

  archive = component['release_archive']
  deployed = component['deployed_tool']
  artifacts_dir = os.path.join(export_dir, 'artifacts', f'v{version}')
  os.makedirs(artifacts_dir, exist_ok=True)

  files_root, files = source_tools.release_files(name)
  if files_root is None:
    raise ComponentError(f'failed to build {name} from source, can\'t create its release archive')

  # regis extracts the archive in its tools directory and looks for the executable in "<path>/"
  # so every file is put under that folder in the archive
  zip_path = os.path.join(artifacts_dir, f'{archive["archive_name"]}.zip')
  with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED) as zip:
    for file in files:
      zip.write(os.path.join(files_root, file), f'{deployed["path"]}/{file}')

  # regis downloads archives in parts (<name>.zip.001, <name>.zip.002, ..) and concatenates them
  if archive['num_zip_files'] != 1:
    raise ComponentError('only single part release archives are supported at the moment')
  part_path = f'{zip_path}.001'
  if os.path.exists(part_path):
    os.remove(part_path)
  os.rename(zip_path, part_path)
  return part_path

def _write_export(repo : str, component : dict, files : dict[str, str], generated : dict[str, str], version : str):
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

  _apply_version_stamps(repo, component, version)

  # stage everything: deletions, and every exported file, even if it's matched by a .gitignore
  _git(['add', '--all'], cwd=repo)
  _git_add_files(repo, exported_files)

def export(name : str, version : str, remote : str, allow_dirty : bool, tag : bool, push : bool):
  config = _load_components_config()
  component = _get_component(config, name)
  version = version or _rex_version()
  remote = remote or component['remote']
  uses_build_system = component.get('uses_build_system', False)

  # Gather the files to export, relative to the root of the standalone repository.
  # source path in rex, keyed by destination path in the standalone repository
  files : dict[str, str] = {}
  if uses_build_system:
    for file in _build_system_files(config):
      files[file] = os.path.join(root, file)

  # files of the component itself always win over the build system files
  for file in _tracked_files(component['path']):
    files[file] = os.path.join(root, component['path'], file)

  if len(files) == 0:
    raise ComponentError(f'no files found for component "{name}" at "{component["path"]}"')

  # Other components can live inside the build system folder (eg. pipeline/toolchain), their changes don't affect this export.
  other_components = [f':(exclude){other["path"]}' for other_name, other in config['components'].items() if other_name != name]
  changes = _uncommitted_changes([component['path']] + (['_rex.py', 'pipeline'] + other_components if uses_build_system else []))
  if changes:
    if not allow_dirty:
      regis.diagnostics.log_err(f'{name} has uncommitted changes in Rex:')
      for change in changes:
        regis.diagnostics.log_err(f'  {change}')
      raise ComponentError('commit the changes first, or pass -allow-dirty to export them anyway')
    regis.diagnostics.log_warn(f'exporting {name} with uncommitted changes')

  repo = _prepare_export_repo(name, component, remote)

  tag_name = f'v{version}'
  if tag and _git(['tag', '--list', tag_name], cwd=repo).strip():
    raise ComponentError(f'tag {tag_name} already exists in the {name} repository. Bump rex.version or pass -version.')

  generated = _generate_build_system_files(config, component, version) if uses_build_system else {}
  try:
    _write_export(repo, component, files, generated, version)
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

  archive = _create_release_archive(name, component, version)
  if archive:
    regis.diagnostics.log_info(f'release archive: {archive}')

  branch = component['branch']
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
    regis.diagnostics.log_info(f'components that depend on {name} download it from: {component["deployed_tool"]["url"].replace("{version}", version)}')

  return 0

###############################################################################
# import
###############################################################################

def _source_archive(source : str, ref : str):
  """Get a tar archive of 'ref' from the given repository (local path or url)."""
  return tarfile.open(fileobj=io.BytesIO(_git_bytes(['archive', '--format=tar', ref], cwd=source)), mode='r:')

def import_(name : str, source : str, ref : str, allow_dirty : bool):
  config = _load_components_config()
  component = _get_component(config, name)
  component_path = component['path']
  component_abs_path = os.path.join(root, component_path)
  uses_build_system = component.get('uses_build_system', False)

  changes = _uncommitted_changes([component_path])
  if changes and not allow_dirty:
    regis.diagnostics.log_err(f'{name} has uncommitted changes in Rex:')
    for change in changes:
      regis.diagnostics.log_err(f'  {change}')
    raise ComponentError('commit or stash the changes first, or pass -allow-dirty to overwrite them')

  if source and _is_local_path(source):
    repo = os.path.abspath(source)
    ref = ref or 'HEAD'
  else:
    repo = _prepare_export_repo(name, component, source or component['remote'])
    ref = ref or f'origin/{component["branch"]}'

  commit = _git(['rev-parse', '--short', f'{ref}^{{commit}}'], cwd=repo).strip()
  regis.diagnostics.log_info(f'importing {name} from {repo} at {ref} ({commit})')

  # Files of the component that are owned by rex. These are skipped on import, as they're replaced on export.
  existing_files = set(_tracked_files(component_path)) if os.path.isdir(component_abs_path) else set()
  build_system = config['build_system']

  def should_import(path : str):
    if not uses_build_system:
      return True
    if path in generated_files:
      return False
    # Shared build system files come from Rex, unless the component has its own version of the file
    if _matches_any(path, build_system['files']) and not _matches_any(path, build_system['exclude']) and path not in existing_files:
      return False
    return True

  imported_files = []
  skipped_files = []
  with _source_archive(repo, ref) as archive:
    members = [m for m in archive.getmembers() if m.isfile()]
    new_files = set(m.name for m in members if should_import(m.name))

    # remove files that no longer exist in the standalone repository
    removed_files = [f for f in existing_files if f not in new_files]
    for file in removed_files:
      os.remove(os.path.join(component_abs_path, file))

    for member in members:
      if member.name not in new_files:
        skipped_files.append(member.name)
        continue
      dst_path = os.path.join(component_abs_path, member.name)
      os.makedirs(os.path.dirname(dst_path), exist_ok=True)
      with archive.extractfile(member) as src, open(dst_path, 'wb') as dst:
        shutil.copyfileobj(src, dst)
      imported_files.append(f'{component_path}/{member.name}')

  _git(['add', '--all', '--', component_path], cwd=root)
  _git_add_files(root, imported_files)

  regis.diagnostics.log_info(f'imported {len(imported_files)} files, removed {len(removed_files)} files')
  if skipped_files:
    regis.diagnostics.log_info(f'skipped {len(skipped_files)} files that are provided by the Rex build system on export')
  regis.diagnostics.log_info(f'the changes are staged in Rex, review them and commit them. (source: {repo} {commit})')
  return 0

###############################################################################
# list
###############################################################################

def list_components():
  config = _load_components_config()
  version = _rex_version()
  for name, component in config['components'].items():
    present = os.path.isdir(os.path.join(root, component['path']))
    status = 'present' if present else 'missing'
    deps = ', '.join(component.get('dependencies', [])) or '-'
    regis.diagnostics.log_no_color(f'{name:<10} v{version}  {component["path"]:<30} ({status})  depends on: {deps}  remote: {component["remote"]}')
  return 0

def main():
  parser = argparse.ArgumentParser(description='Manage the components of Rex that are also released as standalone repositories.')
  subparsers = parser.add_subparsers(dest='action', required=True)

  export_parser = subparsers.add_parser('export', help='Export a component to its standalone repository (~/.rex/export/<component>)')
  export_parser.add_argument('component', help='name of the component to export, or "all"')
  export_parser.add_argument('-version', default=None, help='version to release, defaults to the version in rex.version')
  export_parser.add_argument('-remote', default=None, help='url or path of the standalone repository, defaults to the one in components.json')
  export_parser.add_argument('-allow-dirty', action='store_true', help='export even if the component has uncommitted changes in Rex')
  export_parser.add_argument('-tag', action='store_true', help='tag the export commit with v<version>')
  export_parser.add_argument('-push', action='store_true', help='push the export commit (and tag) to the remote')

  import_parser = subparsers.add_parser('import', help='Import a component from its standalone repository into Rex')
  import_parser.add_argument('component', help='name of the component to import')
  import_parser.add_argument('-source', default=None, help='url or local path of the repository to import from, defaults to the remote in components.json')
  import_parser.add_argument('-ref', default=None, help='branch, tag or commit to import, defaults to the component\'s branch')
  import_parser.add_argument('-allow-dirty', action='store_true', help='import even if the component has uncommitted changes in Rex')

  subparsers.add_parser('list', help='List all components')

  args = parser.parse_args()

  try:
    if args.action == 'list':
      return list_components()

    if args.action == 'export':
      names = list(_load_components_config()['components'].keys()) if args.component == 'all' else [args.component]
      if args.remote and len(names) > 1:
        raise ComponentError('-remote can only be used when exporting a single component')
      for name in names:
        export(name, args.version, args.remote, args.allow_dirty, args.tag, args.push)
      return 0

    if args.action == 'import':
      return import_(args.component, args.source, args.ref, args.allow_dirty)

  except ComponentError as ex:
    regis.diagnostics.log_err(str(ex))
    return 1

if __name__ == '__main__':
  sys.exit(main())
