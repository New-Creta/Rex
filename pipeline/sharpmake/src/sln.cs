using Sharpmake;

namespace rex
{
  // Represents the solution that will be generated
  [Generate]
  public class MainSolution : Solution
  {
    public MainSolution() : base(typeof(RexTarget))
    {
      // The name of the solution.
      Name = "rex";
      GenerateTargets();
    }

    // Configure for all 4 generated targets. Note that the type of the
    // configuration object is of type Solution.Configuration this time.
    // (Instead of Project.Configuration.)
    [Configure]
    public void Configure(Configuration conf, RexTarget target)
    {
      // Puts the generated solution in the root folder.
      conf.SolutionPath = Globals.Root;

      // Because the sharpmake project only gets added to Visual Studio
      // We can only add its dependency if the target development env is Visual Studio
      if (target.DevEnv.IsVisualStudio() && target.Compiler == Compiler.MSVC)
      {
        conf.AddProject<SharpmakeProject>(target);
      }

      // The source code of the toolchain (ninja and sharpmake) is only added to Visual Studio
      if (target.DevEnv.IsVisualStudio())
      {
        AddToolchainProjects(conf, target);
      }

      if (ProjectGen.Settings.UnitTestsEnabled)
      {
        conf.AddProject<RexStdTest>(target);
        conf.AddProject<RexEngineUnitTest>(target);
      }

      if (ProjectGen.Settings.FuzzyTestingEnabled)
      {
        conf.AddProject<RexStdFuzzy>(target);
        conf.AddProject<RexEngineFuzzyTest>(target);
      }

      if (ProjectGen.Settings.AutoTestsEnabled)
      {
        conf.AddProject<RexEngineAutoTest>(target);
        conf.AddProject<ReginaAutoTest>(target);
      }

      if (ProjectGen.Settings.EnableDefaultGeneration)
      {
        conf.AddProject<Regina>(target);
        conf.AddProject<NtfsJournalParser>(target);
        conf.AddProject<DokanFs>(target);
        conf.AddProject<ProjectedFileSystem>(target);
        conf.AddProject<ConsoleApp>(target);
        conf.AddProject<BackupCreator>(target);
      }

      conf.AddProject<PokemonProject>(target);
      // conf.AddProject<PokemonOgProject>(target);
    }

    // Add the projects of the toolchain tools Rex keeps in source form (see toolchain.cs).
    // They're not built when building the solution, build them explicitly from the project's context menu instead.
    // - ninja is the build system every other project builds with, it can't be overwritten while those builds run.
    //   Building it from Visual Studio runs build_toolchain.py, so the pipeline picks up the new build.
    // - sharpmake's projects build into sharpmake's own folders, which only checks that they compile.
    //   The pipeline only uses a new build of sharpmake after running "build_toolchain.py sharpmake".
    private void AddToolchainProjects(Configuration conf, RexTarget target)
    {
      conf.AddProject<NinjaToolchainProject>(target, inactiveProject: true);

      foreach (string projectFile in Toolchain.SharpmakeProjectFiles)
      {
        conf.AddProjectByPath(projectFile, Toolchain.SharpmakeSolutionFolder);
      }
    }

    protected void GenerateTargets()
    {
      AddTargets(RexTarget.CreateTargets().ToArray());
    }
  }
}