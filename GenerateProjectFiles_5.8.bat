@echo off
setlocal EnableDelayedExpansion

set "PROJECT_DIR=%~dp0"
set "UBT="
set "UE_ROOT="

for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.8" /v InstalledDirectory 2^>nul') do set "UE_ROOT=%%B"
if not defined UE_ROOT (
  for /f "tokens=2,*" %%A in ('reg query "HKCU\SOFTWARE\EpicGames\Unreal Engine\5.8" /v InstalledDirectory 2^>nul') do set "UE_ROOT=%%B"
)
if not defined UE_ROOT (
  if exist "E:\Unreal\git\UE_5.8\Engine\Build\BatchFiles\Build.bat" set "UE_ROOT=E:\Unreal\git\UE_5.8"
)
if not defined UE_ROOT (
  if exist "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" set "UE_ROOT=C:\Program Files\Epic Games\UE_5.8"
)

if not defined UE_ROOT (
  echo Could not find UE 5.8 installation.
  exit /b 1
)

set "UBT=%UE_ROOT%\Engine\Build\BatchFiles\Build.bat"
if not exist "%UBT%" (
  echo Build.bat not found under %UE_ROOT%
  exit /b 1
)

echo Generating Visual Studio project files for UE 5.8...
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" -projectfiles -project="%PROJECT_DIR%DiffusePBRGenerator.uproject" -game -engine
exit /b %ERRORLEVEL%
