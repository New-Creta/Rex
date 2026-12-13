@echo off

rem Deletes every file and folder that's ignored by git (intermediates, downloaded tools and externals, generated solutions, ..)
rem bringing the repository back to the state of a fresh clone.
rem Tracked files and untracked files that aren't ignored (eg. new source files you haven't added yet) are kept.
rem
rem Note: this also deletes the .rex folder, so the next setup downloads all tools again.
rem       Nested git repositories (eg. export clones in .rex/export) are skipped, as they might hold unpushed commits.
rem
rem usage: clean.bat [-y]
rem   -y   don't ask for confirmation

setlocal
pushd "%~dp0"

rem git clean -X only removes files matched by the .gitignore files, -d includes directories.
echo The following files and folders will be deleted:
git clean -n -d -X
if %errorlevel% neq 0 goto Error

if /i "%~1"=="-y" goto Clean
choice /m "Delete them"
rem only delete on an explicit yes (errorlevel 1). No (2) or a failing prompt (255) cancels.
if errorlevel 2 goto Cancelled
if not errorlevel 1 goto Cancelled

:Clean
git clean -f -d -X
if %errorlevel% neq 0 goto Error
echo Repository is clean. Run generate_project_files.bat or "py _rex.py setup" to set it up again.
goto Done

:Cancelled
echo Nothing was deleted.
goto Done

:Error
echo Failed to clean the repository.
popd
pause
exit /b 1

:Done
popd
exit /b 0
