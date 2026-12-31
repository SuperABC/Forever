@echo off
set ENGINE=C:\Workspace\UE5\Engine\UE_5.7
set PROJECT=C:\Workspace\UE5\Projects\Forever\Forever_UE\Forever.uproject
set ARCHIVE=C:\Workspace\UE5\Projects\Forever\Forever_UE\Saved\Archive
set BINDIR=C:\Workspace\UE5\Projects\Forever\Forever_UE\Binaries\Win64

if exist "%ARCHIVE%" rmdir /s /q "%ARCHIVE%"
if exist "%~dp0Saved\Cooked\Windows" rmdir /s /q "%~dp0Saved\Cooked\Windows"

del /f /q "%BINDIR%\Forever.exe"    2>nul
del /f /q "%BINDIR%\Forever.target" 2>nul
del /f /q "%BINDIR%\Forever.lib"    2>nul
del /f /q "%BINDIR%\Forever.exp"    2>nul

rem Terrain layer textures must be 1024 BC7/BC5 and non-streamed: TerrainMaterialBuilder copies their cooked blocks into the
rem terrain layer arrays at runtime (it can not read source pixels in a packaged build). See Tools\TerrainMaterial\README.md.
rem (The script path needs forward slashes: unreal's -script parser treats "\U" in "UE5" as an escape.)
set "PREP=%~dp0Tools\TerrainMaterial\prepare_terrain_textures.py"
"%ENGINE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" -run=pythonscript -script="%PREP:\=/% /Game/Asset/Basic/Terrain/Mods /Game/Asset/Core/Terrain/Plain" -unattended
if errorlevel 1 goto :fail

call "%ENGINE%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
  -project="%PROJECT%" -noP4 -platform=Win64 -clientconfig=Development ^
  -build -cook -allmaps -stage -pak -archive ^
  -archivedirectory="%ARCHIVE%"
if errorlevel 1 goto :fail

rem Copy Resource/ into the archive: these are plain files read through config paths, not
rem cooked assets/pak contents. A junction back to the dev tree does not work after distribution.
rem The archive's project folder is named "Forever" (matches Forever.uproject), not
rem "Forever_UE" (just this repo dir's name) -- FPaths::ProjectDir() resolves to
rem <archive>\Windows\Forever\ in the packaged build.
rem
rem x64/Release stays a junction for dev convenience. The archive's Resource copy is standalone.
if exist "%ARCHIVE%\Windows\Forever\Resource" rmdir /s /q "%ARCHIVE%\Windows\Forever\Resource"
xcopy "%~dp0Resource" "%ARCHIVE%\Windows\Forever\Resource\" /E /I /Y /Q >nul
if errorlevel 1 goto :fail
if exist "%ARCHIVE%\Windows\Forever\x64" rmdir /s /q "%ARCHIVE%\Windows\Forever\x64"
mkdir "%ARCHIVE%\Windows\Forever\x64"
mklink /J "%ARCHIVE%\Windows\Forever\x64\Release" "%~dp0x64\Release"
if errorlevel 1 goto :fail

echo Done.
goto :end
:fail
echo Failed.
exit /b 1
:end
