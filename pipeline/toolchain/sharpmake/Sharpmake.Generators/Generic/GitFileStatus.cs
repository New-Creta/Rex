using System;
using System.IO;
using System.Collections.Generic;
using LibGit2Sharp;

namespace Sharpmake.Generators.Generic
{
    // Git status of the repository sharpmake is run from, queried once per sharpmake run and stored as lookups,
    // so checking a source file doesn't hit the git API.
    // Generators are created for every project being generated, possibly on multiple threads,
    // so this is computed lazily (and thread-safe) the first time it's needed and only read afterwards.
    internal sealed class GitFileStatus
    {
        // Null if sharpmake isn't run from a git repository.
        // It's possible a user downloaded a zip from github instead of cloning
        public static GitFileStatus Instance => s_instance.Value;

        public RepositoryStatus Status { get; }

        private readonly HashSet<string> _modifiedFiles = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        private readonly HashSet<string> _newFiles = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        private static readonly Lazy<GitFileStatus> s_instance = new Lazy<GitFileStatus>(Create);

        private static GitFileStatus Create()
        {
            string workingDirectory = Directory.GetCurrentDirectory();
            if (!Repository.IsValid(workingDirectory))
            {
                return null;
            }

            return new GitFileStatus(new Repository(workingDirectory));
        }

        private GitFileStatus(Repository repo)
        {
            // Ignore case here or we get errors.
            // Only write it when needed, setting it rewrites .git/config
            var ignoreCase = repo.Config.Get<bool>("core.ignorecase", ConfigurationLevel.Local);
            if (ignoreCase == null || !ignoreCase.Value)
            {
                repo.Config.Set("core.ignorecase", true);
            }

            Status = repo.RetrieveStatus();

            AddStatusEntries(repo, _modifiedFiles, Status.Added);
            AddStatusEntries(repo, _modifiedFiles, Status.Modified);
            AddStatusEntries(repo, _modifiedFiles, Status.Staged);
            AddStatusEntries(repo, _modifiedFiles, Status.RenamedInIndex);
            AddStatusEntries(repo, _modifiedFiles, Status.RenamedInWorkDir);

            AddStatusEntries(repo, _newFiles, Status.Untracked);
        }

        // Returns true if the file is added, modified, staged or renamed
        public bool IsModified(string filepath)
        {
            return _modifiedFiles.Contains(Util.PathMakeStandard(filepath));
        }

        // Returns true if the file is not tracked by git
        public bool IsUntracked(string filepath)
        {
            return _newFiles.Contains(Util.PathMakeStandard(filepath));
        }

        private static void AddStatusEntries(Repository repo, HashSet<string> set, IEnumerable<StatusEntry> entries)
        {
            foreach (StatusEntry entry in entries)
            {
                set.Add(Util.PathMakeStandard(Path.Combine(repo.Info.WorkingDirectory, entry.FilePath)));
            }
        }
    }
}
