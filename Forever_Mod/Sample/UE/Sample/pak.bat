@echo off
set ENGINE=C:\Workspace\UE5\Engine\UE_5.7
for %%I in ("%~dp0.") do set "NAME=%%~nI"
set PROJECT=%~dp0%NAME%.uproject
set COOKED_OUT=%~dp0Saved\Cooked\Windows\%NAME%\Plugins\%NAME%\Content
set COOKED_SHADERS=%~dp0Saved\Cooked\Windows\%NAME%\Content
set PAK_DIR=%~dp0Plugins\%NAME%_Pak

rem This project has no C++ source: it loads the game's prebuilt editor module (Binaries\Win64\UnrealEditor-Forever.dll) so that
rem blueprints whose parent class lives in the game can be opened and cooked here. See Forever_Mod\README.md.
rem   - the main project is next to this repository folder and built: take its current dll, module manifest and version
rem   - no main project: use the binaries that are already in Binaries\Win64 as they are
rem   - neither: stop here. Without the dll an unattended cook just exits without saying why.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Scripts\update_forever_binaries.ps1"
if errorlevel 1 goto :fail
if not exist "%~dp0Binaries\Win64\UnrealEditor-Forever.dll" goto :nobinaries

rem The blueprint interface version goes into the pak; the packaged game refuses to mount a pak whose version differs from its
rem own. Keep the packing steps below in step with Forever_UE\Tools\ModSDK\Template\pak.bat.
set "VERSION_FILE=%~dp0Binaries\Win64\ForeverBlueprintVersion.txt"
if not exist "%VERSION_FILE%" goto :nobinaries

if not exist "%PAK_DIR%" mkdir "%PAK_DIR%"
if exist "%PAK_DIR%\%NAME%.pak" del "%PAK_DIR%\%NAME%.pak"
if exist "%~dp0Saved\Cooked" rmdir /s /q "%~dp0Saved\Cooked"

rem Terrain layer textures (<plugin>/TerrainLayers/*, names ending _B/_N/_ORM or Diffuse/Normal/Roughness) must be 1024 BC7/BC5
rem and non-streamed so the game can copy their cooked blocks into its terrain layer arrays. Folder missing = nothing to do.
rem See Forever_UE\Tools\TerrainMaterial\README.md. (Forward slashes in the script path: "\U" would be read as an escape.)
for %%I in ("%~dp0..\..\..\..\Forever_UE\Tools\TerrainMaterial\prepare_terrain_textures.py") do set "PREP=%%~fI"
"%ENGINE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" -run=pythonscript -script="%PREP:\=/% /%NAME%/TerrainLayers" -unattended
if errorlevel 1 goto :fail

"%ENGINE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" ^
  -run=Cook -TargetPlatform=Windows -unversioned -CookAll -stdout -unattended
if errorlevel 1 goto :fail
rem A brand-new project's very first cook skips the plugin content without reporting anything (see Forever_UE\Tools\ModSDK\Template\pak.bat).
if not exist "%COOKED_OUT%" (
  echo Nothing was cooked from Plugins\%NAME%\Content. If this project was just created, run pak.bat again.
  goto :fail
)

powershell -Command "$src='%COOKED_OUT%'; $shaders='%COOKED_SHADERS%'; $lines = Get-ChildItem -Recurse -File $src | ForEach-Object { $rel=$_.FullName.Substring($src.Length+1).Replace('\','/'); '\"'+$_.FullName+'\" \"../../../%NAME%/Content/'+$rel+'\"' }; $shaderLines = Get-ChildItem -File $shaders -Filter 'ShaderArchive-%NAME%-*.ushaderbytecode' | ForEach-Object { '\"'+$_.FullName+'\" \"../../../%NAME%/Content/'+$_.Name+'\"' }; $versionLine = '\"%VERSION_FILE%\" \"../../../%NAME%/Content/ForeverBlueprintVersion.txt\"'; (@($lines) + @($shaderLines) + $versionLine) | Set-Content '%PAK_DIR%\filelist.txt' -Encoding ASCII"
if errorlevel 1 goto :fail

"%ENGINE%\Engine\Binaries\Win64\UnrealPak.exe" "%PAK_DIR%\%NAME%.pak" -Create="%PAK_DIR%\filelist.txt" -compress
if errorlevel 1 goto :fail

del "%PAK_DIR%\filelist.txt"
echo Done.
goto :end

:nobinaries
echo The game's prebuilt editor module is not in "%~dp0Binaries\Win64".
echo Build Forever_UE and run this again, or copy Binaries\Win64 from the mod SDK into this project.

:fail
echo Failed.
exit /b 1

:end
