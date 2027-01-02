using Sharpmake;
using System.IO;

// The toolchain tools Rex keeps in source form (see pipeline/config/toolchain.json)
// are added to the Visual Studio solution, so their source code can be browsed, edited and debugged from there.
// They're not part of the rex build pipeline itself, they're built by pipeline/scripts/build_toolchain.py.
public static class Toolchain
{
  // The solution folder the toolchain projects are placed in
  public static readonly string SolutionFolder = "_Toolchain";

  public static string Root
  {
    get
    {
      return Path.Combine(Globals.Root, "pipeline", "toolchain");
    }
  }

  public static string BuildScriptPath
  {
    get
    {
      return Path.Combine(Globals.Root, "pipeline", "scripts", "build_toolchain.py");
    }
  }

  // Where build_toolchain.py puts the tools it builds from source
  public static string OutputRoot
  {
    get
    {
      return Path.Combine(Globals.ToolsRoot, "from_source");
    }
  }

  // Sharpmake already has its own project files, these get added to the solution as they are.
  public static readonly string SharpmakeSolutionFolder = Path.Combine(SolutionFolder, "Sharpmake");
  public static string[] SharpmakeProjectFiles
  {
    get
    {
      string sharpmakeRoot = Path.Combine(Root, "sharpmake");
      return new string[]
      {
        Path.Combine(sharpmakeRoot, "Sharpmake", "Sharpmake.csproj"),
        Path.Combine(sharpmakeRoot, "Sharpmake.Application", "Sharpmake.Application.csproj"),
        Path.Combine(sharpmakeRoot, "Sharpmake.Generators", "Sharpmake.Generators.csproj"),
        Path.Combine(sharpmakeRoot, "Sharpmake.Platforms", "Sharpmake.CommonPlatforms", "Sharpmake.CommonPlatforms.csproj"),
        Path.Combine(sharpmakeRoot, "LibGit2Sharp", "LibGit2Sharp.csproj"),
      };
    }
  }
}

// Ninja doesn't have a Visual Studio project of its own, so we generate one.
// It's a makefile project that builds ninja the same way the setup does, through build_toolchain.py,
// which puts it where the rest of the pipeline expects it.
// Like the other Visual Studio only projects, it doesn't get ninja files generated for it.
[Generate]
public class NinjaToolchainProject : Project
{
  public NinjaToolchainProject() : base(typeof(RexTarget), typeof(RexConfiguration))
  {
    Name = "Ninja";
    SourceRootPath = Path.Combine(Toolchain.Root, "ninja", "src");

    // Only for Visual Studio, ninja itself is not built through the rex build pipeline
    AddTargets(RexTarget.CreateTargetsForDevEnv(ProjectGen.Settings.IDE.ToDevEnv()).ToArray());
  }

  [Configure]
  public void Configure(RexConfiguration conf, RexTarget target)
  {
    conf.Name = target.Config.ToString().ToLower();
    conf.ProjectPath = Path.Combine(Globals.BuildFolder, ProjectGen.Settings.IntermediateDir, target.DevEnv.ToString(), Name);
    conf.SolutionFolder = Toolchain.SolutionFolder;

    // Only used for IntelliSense, these match what ninja's configure.py uses on Windows
    conf.IncludePaths.Add(SourceRootPath);
    conf.Defines.Add("NOMINMAX");
    conf.Defines.Add("_CRT_SECURE_NO_WARNINGS");
    conf.Defines.Add("_HAS_EXCEPTIONS=0");

    // build_toolchain.py only has one way of building ninja, so every config builds the same executable.
    // There's no clean step, build_toolchain.py builds incrementally.
    string buildCommand = $"\"{Globals.VenvPython}\" \"{Toolchain.BuildScriptPath}\" ninja";
    conf.CustomBuildSettings = new Configuration.NMakeBuildSettings();
    conf.CustomBuildSettings.BuildCommand = buildCommand;
    conf.CustomBuildSettings.RebuildCommand = buildCommand;
    conf.CustomBuildSettings.CleanCommand = "";
    conf.CustomBuildSettings.OutputFile = Path.Combine(Toolchain.OutputRoot, "ninja", "ninja.exe");
  }
}
