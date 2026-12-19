@echo off
setlocal

rem Self-test of the Sample mods: build Cpp\Sample.sln (Release x64), build ModTest (Forever_UE\Source\Test\Mod\ModTest.sln),
rem then run ModTest on Sample.dll. Mods referenced from Basic are resolved with --with Basic.dll; each mod's arguments come
rem from Resource\config_sample.json. Report: Saved\ModTest\modtest.txt / modtest.json. Exit code: 0 = all checks passed.
rem See README.md (section on self-test) and Forever_UE\Source\Test\Mod\ModTest.md.

set "HERE=%~dp0"
for %%I in ("%HERE%..\..\Forever_UE") do set "MAIN=%%~fI"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "MSBUILD="
if exist "%VSWHERE%" for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do set "MSBUILD=%%i"
if not defined MSBUILD goto :nomsbuild

echo ==== Building Sample.sln ====
"%MSBUILD%" "%HERE%Cpp\Sample.sln" /p:Configuration=Release /p:Platform=x64 /m /v:m /nologo
if errorlevel 1 goto :fail

rem Always build ModTest too (incremental): a ModTest built against an older Dependence would reject Sample.dll.
echo ==== Building ModTest.sln ====
"%MSBUILD%" "%MAIN%\Source\Test\Mod\ModTest.sln" /p:Configuration=Release /p:Platform=x64 /m /v:m /nologo
if errorlevel 1 goto :fail

if not exist "%MAIN%\x64\Release\Basic.dll" goto :nobasic

echo ==== ModTest ====
"%MAIN%\x64\Release\ModTest.exe" "%HERE%Cpp\x64\Release" --with "%MAIN%\x64\Release\Basic.dll" --config "%HERE%Resource\config_sample.json" --out "%HERE%Saved\ModTest"
if errorlevel 1 goto :failed
echo ==== All ModTest checks passed ====
exit /b 0

:failed
echo ==== ModTest found failures, see %HERE%Saved\ModTest\modtest.txt ====
exit /b 1

:nomsbuild
echo MSBuild not found (needs Visual Studio 2022 with the C++ workload).
exit /b 2

:nobasic
echo %MAIN%\x64\Release\Basic.dll not found: build Forever_UE\Source\Framework.sln (Release x64) first.
exit /b 2

:fail
echo ==== BUILD FAILED ====
exit /b 1
