import json
import os
import regis.diagnostics

# Used to detect if a default was passed to load_file, as None is a valid default
_no_default = object()

def load_file(path, default = _no_default):
  """Load a json file.
  If the file doesn't exist, 'default' is returned when it's given.
  Otherwise an error is logged and None is returned."""
  if not os.path.exists(path):
    if default is not _no_default:
      return default

    regis.diagnostics.log_err(f"Failed to load json, file does not exist '{path}'")
    return None

  try:
    with open(path) as f:
      return json.load(f)
  except json.decoder.JSONDecodeError as ex:
    regis.diagnostics.log_err(f'Failed to decode json: {ex}')
    return {}

def save_file(path : str, data):
  with open(path, "w") as f:
    json.dump(data, f, indent=2)
