using System.Linq;
using System.IO;
using System.Collections.Generic;
using System.Text.Json;
using Sharpmake;

[module: Sharpmake.Reference("System.Text.Json.dll")]

// This class matches the settings.json file found in
// pipeline/config/settings.json
public class BuildSettings
{
  public string intermediate_folder { get; set; }
  public string[] misc_folders { get; set; }
  public string[] misc_extensions { get; set; }
  public string build_folder { get; set; }
  public string tests_folder { get; set; }
  public string tools_folder { get; set; }
  public string libs_folder { get; set; }
  public string source_folder { get; set; }
  public string coverage_folder { get; set; }
  public string asan_folder { get; set; }
  public string ubsan_folder { get; set; }
  public string clang_tools_project_extension { get; set; }
}

// Global variables, accessible throughout sharpmake scripts
public class Globals
{
  static readonly private string folder_in_root = "pipeline";
  static private string root;
  static private string source_root;
  static private string thirdparty_root;
  static private string sharpmake_root;
  static private BuildSettings settings = null;

  static public string Root
  {
    get
    {
      return root;
    }
  }
  static public string DataRoot
  {
    get
    {
      return Path.Combine(Root, "data");
    }
  }
  static public string SourceRoot
  {
    get
    {
      return Path.Combine(root, settings.source_folder);
    }
  }
  
  static public string TestsRoot
  {
    get
    {
      return Path.Combine(root, settings.tests_folder);
    }
  }
  static public string ThirdpartyRoot
  {
    get
    {
      return thirdparty_root;
    }
  }
  static public string EngineRoot
  {
    get
    {
      return Path.Combine(source_root, "1_engine");
    }
  }
  // rex_std is part of rex and also released as a standalone repository (see pipeline/config/export.json)
  // It's first party code, but it's also a standalone repository, so it's treated like a thirdparty project in some places
  static public string RexStdRoot
  {
    get
    {
      return Path.Combine(EngineRoot, "rex_std");
    }
  }
  static public string SharpmakeRoot
  {
    get
    {
      return sharpmake_root;
    }
  }
  static public string ToolsRoot
  {
    get
    {
      return Path.Combine(root, settings.intermediate_folder, settings.tools_folder);
    }
  }
  static public string LibsRoot
  {
    get
    {
      return Path.Combine(root, settings.intermediate_folder, settings.libs_folder);
    }
  }

  static public string BuildFolder
  {
    get
    {
      return Path.Combine(root, settings.intermediate_folder, settings.build_folder);
    }
  }

  static public string ClangToolsProjectExtension
  {
    get
    {
      return settings.clang_tools_project_extension;
    }
  }

  // Initialize the global variables, based on the settings file loaded from disk
  static public void Init()
  {
    root = Utils.FindInParent(Directory.GetCurrentDirectory(), folder_in_root);

    string settings_json_path = Path.Combine(root, "pipeline", "config", "settings.json");
    string json_blob = File.ReadAllText(settings_json_path);
    settings = JsonSerializer.Deserialize<BuildSettings>(json_blob);

    source_root = Path.Combine(root, settings.source_folder);
    thirdparty_root = Path.Combine(source_root, "0_thirdparty");
    sharpmake_root = Path.Combine(root, "pipeline", "sharpmake");

    Builder.Instance.LogWriteLine($"Root path:{root}");
  }
}
