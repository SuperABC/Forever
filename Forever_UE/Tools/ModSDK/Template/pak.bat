@echo off
setlocal
rem Cook this mod project and pack the plugin's content into Plugins\<Name>_Pak\<Name>.pak for the packaged game.
rem <Name> = this folder's name = the .uproject name = the content plugin's name (assets are /<Name>/... in the game).
rem See README.md of the mod SDK.

rem ---- Unreal Engine 5.7 (the same version the game was built with): UE_ENGINE_DIR, else the launcher's registry entry, else the default path.
set "ENGINE=%UE_ENGINE_DIR%"
if not defined ENGINE for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.7" /v InstalledDirectory 2^>nul') do set "ENGINE=%%B"
if not defined ENGINE set "ENGINE=C:\Program Files\Epic Games\UE_5.7"
if not exist "%ENGINE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" (
  echo Unreal Engine 5.7 not found at "%ENGINE%". Set UE_ENGINE_DIR to its install folder.
  goto :fail
)

for %%I in ("%~dp0.") do set "NAME=%%~nI"
set "PROJECT=%~dp0%NAME%.uproject"
set "COOKED_OUT=%~dp0Saved\Cooked\Windows\%NAME%\Plugins\%NAME%\Content"
set "COOKED_SHADERS=%~dp0Saved\Cooked\Windows\%NAME%\Content"
set "PAK_DIR=%~dp0Plugins\%NAME%_Pak"

rem ---- The blueprint interface version of the game classes in Binaries\Win64 (shipped with the SDK). It goes into the pak;
rem the game refuses to mount a pak whose version differs from its own.
set "VERSION_FILE=%~dp0Binaries\Win64\ForeverBlueprintVersion.txt"
rem Without the dll an unattended cook just exits without saying why, so check for it here.
if not exist "%~dp0Binaries\Win64\UnrealEditor-Forever.dll" goto :nobinaries
if not exist "%VERSION_FILE%" goto :nobinaries

if not exist "%PAK_DIR%" mkdir "%PAK_DIR%"
if exist "%PAK_DIR%\%NAME%.pak" del "%PAK_DIR%\%NAME%.pak"
if exist "%~dp0Saved\Cooked" rmdir /s /q "%~dp0Saved\Cooked"

rem ---- Terrain layer textures (<plugin>\Content\TerrainLayers\*) must be 1024 BC7/BC5 and non-streamed so the game can copy their
rem cooked blocks into its terrain layer arrays. Only needed when the folder exists.
rem (Forward slashes in the script path: "\U" would be read as an escape.)
if exist "%~dp0Plugins\%NAME%\Content\TerrainLayers" (
  set "PREP=%~dp0Tools\prepare_terrain_textures.py"
  call :prep
  if errorlevel 1 goto :fail
)

call :cook
if errorlevel 1 goto :fail
rem On the very first launch of a brand-new project the cook does not see the plugin's content folder (it is missing from the
rem search paths and nothing is reported), which would produce a nearly empty pak. A second cook of the same project is fine.
if not exist "%COOKED_OUT%" (
  echo The plugin content was not cooked - expected once for a brand-new project. Cooking again...
  call :cook
  if errorlevel 1 goto :fail
)
if not exist "%COOKED_OUT%" (
  echo Nothing was cooked from Plugins\%NAME%\Content. Put the mod's assets there.
  goto :fail
)

powershell -NoProfile -Command "$src='%COOKED_OUT%'; $shaders='%COOKED_SHADERS%'; $lines = @(Get-ChildItem -Recurse -File $src | ForEach-Object { $rel=$_.FullName.Substring($src.Length+1).Replace('\','/'); '\"'+$_.FullName+'\" \"../../../%NAME%/Content/'+$rel+'\"' }); $shaderLines = @(Get-ChildItem -File $shaders -Filter 'ShaderArchive-%NAME%-*.ushaderbytecode' | ForEach-Object { '\"'+$_.FullName+'\" \"../../../%NAME%/Content/'+$_.Name+'\"' }); $versionLine = '\"%VERSION_FILE%\" \"../../../%NAME%/Content/ForeverBlueprintVersion.txt\"'; ($lines + $shaderLines + $versionLine) | Set-Content '%PAK_DIR%\filelist.txt' -Encoding ASCII"
if errorlevel 1 goto :fail

"%ENGINE%\Engine\Binaries\Win64\UnrealPak.exe" "%PAK_DIR%\%NAME%.pak" -Create="%PAK_DIR%\filelist.txt" -compress
if errorlevel 1 goto :fail

del "%PAK_DIR%\filelist.txt"
echo Done: %PAK_DIR%\%NAME%.pak
goto :end

:cook
"%ENGINE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" ^
  -run=Cook -TargetPlatform=Windows -unversioned -CookAll -stdout -unattended
exit /b %errorlevel%

:prep
"%ENGINE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" -run=pythonscript -script="%PREP:\=/% /%NAME%/TerrainLayers" -unattended
exit /b %errorlevel%

:nobinaries
echo The game's prebuilt editor module is not in "%~dp0Binaries\Win64".
echo Copy Binaries\Win64 from the mod SDK into this project.

:fail
echo Failed.
exit /b 1

:end
