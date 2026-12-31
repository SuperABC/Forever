@echo off
setlocal

rem Usage: run_tests.bat [quick^|full] [core^|ue^|package^|all]
rem   quick (default): small map, few seeds, 3 months, 10s perf sample. full: 1024 map, more seeds, 24 months, 30s perf sample.
rem   core: ModTest.exe on every mod dll under the config's dll_paths (unit tests, field checks, duplicate mod ids), then CoreTest.exe (no rendering).
rem   ue:   Source/Test/UE module via -ForeverTest. Headless suites run with -nullrhi; perform, night, commute, junction and ride run in a window.
rem   package: pak.bat (BuildCookRun: build+cook+stage+pak), then the packaged Forever.exe runs boot,components and traffic, started with the test config (mounts the mod paks). Part of "all" in full mode only (slow).
rem   Build first: build.bat (or MSBuild Source\Test\Core\CoreTest.sln + Source\Test\Mod\ModTest.sln + UBT ForeverEditor)

set "ROOT=%~dp0..\.."
set "MODE=%~1"
if "%MODE%"=="" set "MODE=quick"
set "WHICH=%~2"
if "%WHICH%"=="" set "WHICH=all"
set "ENGINE=C:\Workspace\UE5\Engine\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "ENGINE_GUI=C:\Workspace\UE5\Engine\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe"
rem Tests use their own config (Source\Test\config.json), never the game's Resource\Config\config.json (the menu rewrites that one).
rem UE runs pass the config path as the only argument (no map): the menu is skipped and a game starts with that config, which is not written back.
set "TESTCONFIG=%ROOT%\Source\Test\config.json"
set "PERFSEC=10"
if "%MODE%"=="full" set "PERFSEC=30"
set "RESULT=0"
rem %DATE% depends on the regional format (it can start with the weekday), so take the timestamp from PowerShell.
for /f %%i in ('powershell -NoProfile -Command "Get-Date -Format yyyyMMdd_HHmmss"') do set "STAMP=%%i"
set "RUNDIR=%ROOT%\Saved\TestReports\%STAMP%"
set "OUT=%RUNDIR%\core"
mkdir "%RUNDIR%" 2>nul
rem summarize.py only compares metrics with earlier runs of the same mode (quick and full use different map sizes, seeds and months).
>"%RUNDIR%\mode.txt" echo %MODE%

if "%WHICH%"=="ue" goto :ue
if "%WHICH%"=="package" goto :package

if not exist "%ROOT%\x64\Release\CoreTest.exe" (
	echo CoreTest.exe not found, build Source\Test\Core\CoreTest.sln first.
	exit /b 2
)
if not exist "%ROOT%\x64\Release\ModTest.exe" (
	echo ModTest.exe not found, build Source\Test\Mod\ModTest.sln first.
	exit /b 2
)
echo ==== Mod pipeline: ModTest on all configured mod dlls ====
pushd "%ROOT%"
x64\Release\ModTest.exe --config "%TESTCONFIG%" --out "%RUNDIR%\mod"
if errorlevel 1 set "RESULT=1"
popd
echo ==== Core pipeline (%MODE%) ====
pushd "%ROOT%"
x64\Release\CoreTest.exe "%TESTCONFIG%" --suite all --%MODE% --out "%OUT%"
if errorlevel 1 set "RESULT=1"
popd

:ue
if "%WHICH%"=="core" goto :summary
echo ==== UE pipeline (%MODE%): headless suites ====
"%ENGINE%" "%ROOT%\Forever.uproject" "%TESTCONFIG%" -game -nullrhi -unattended -nosplash -nosound -stdout -ForeverTest=boot,components,streaming,assets,detour,saveload -ForeverTestOut="%RUNDIR%\ue" > "%RUNDIR%\ue_headless.log" 2>&1
if errorlevel 1 set "RESULT=1"
rem Time skip and the rush-hour run need the fade widget to tick, which only happens with rendering, so they run in a window.
echo ==== UE pipeline (%MODE%): rendered suites ====
"%ENGINE_GUI%" "%ROOT%\Forever.uproject" "%TESTCONFIG%" -game -windowed -ResX=960 -ResY=540 -unattended -nosplash -nosound -log -ForeverTest=perform,night,commute,junction,ride -ForeverTestPerfSeconds=%PERFSEC% -ForeverTestOut="%RUNDIR%\ue_rendered"
if errorlevel 1 set "RESULT=1"
rem changes modifies world state (weather, NPCs, vehicles...), so it gets its own process, last.
echo ==== UE pipeline (%MODE%): changes suite ====
"%ENGINE_GUI%" "%ROOT%\Forever.uproject" "%TESTCONFIG%" -game -windowed -ResX=960 -ResY=540 -unattended -nosplash -nosound -log -ForeverTest=changes -ForeverTestOut="%RUNDIR%\ue_changes"
if errorlevel 1 set "RESULT=1"

if "%WHICH%"=="ue" goto :summary
if "%MODE%"=="full" goto :package
if "%WHICH%"=="package" goto :package
goto :summary

:package
echo ==== Package pipeline: pak.bat (build, cook, stage, pak) ====
set "PKGARCH=%ROOT%\Saved\Archive\Windows"
set "PKGOUT=%RUNDIR%\package"
mkdir "%PKGOUT%" 2>nul
call "%ROOT%\pak.bat" > "%PKGOUT%\pak.log" 2>&1
if errorlevel 1 (
	echo PACKAGING FAILED, see %PKGOUT%\pak.log
	set "RESULT=1"
	goto :summary
)
if not exist "%PKGARCH%\Forever.exe" (
	echo PACKAGING FAILED: %PKGARCH%\Forever.exe missing
	set "RESULT=1"
	goto :summary
)
if not exist "%PKGARCH%\Forever\Content\Paks\Forever-Windows.pak" (
	echo PACKAGING FAILED: pak file missing
	set "RESULT=1"
	goto :summary
)
rem The packaged exe is started the same way as the editor suites: the test config path as the only positional argument, so the
rem game starts through the normal "start game" path. That path mounts the mods' own paks (built by each mod's pak.bat, not by
rem this script); opening /Game/Levels/World directly skips the mount and every mod asset fails to load.
echo ==== Package pipeline: packaged exe boot + components (headless) ====
"%PKGARCH%\Forever.exe" "%TESTCONFIG%" -nullrhi -unattended -nosplash -nosound -stdout -ForeverTest=boot,components -ForeverTestOut="%PKGOUT%" > "%PKGOUT%\packaged.log" 2>&1
if errorlevel 1 (
	echo PACKAGED RUN FAILED, see %PKGOUT%\packaged.log
	set "RESULT=1"
)
rem traffic: the packaged build crashed in Chaos (vehicle destroyed while physics ran) only with a walking player among cars, so run it windowed with rendering.
echo ==== Package pipeline: packaged exe traffic (windowed) ====
"%PKGARCH%\Forever.exe" "%TESTCONFIG%" -windowed -ResX=960 -ResY=540 -unattended -nosplash -nosound -ForeverTest=traffic -ForeverTestTrafficSeconds=180 -ForeverTestOut="%PKGOUT%\traffic" > "%PKGOUT%\packaged_traffic.log" 2>&1
if errorlevel 1 (
	echo PACKAGED TRAFFIC RUN FAILED, see %PKGOUT%\packaged_traffic.log
	set "RESULT=1"
)

:summary
rem Summarize every report of this run (core, mod, ue*, package) into summary.md; metrics are compared with the latest earlier run that has the same report.
python "%~dp0summarize.py" "%RUNDIR%" > nul

echo Reports: %RUNDIR%
exit /b %RESULT%
