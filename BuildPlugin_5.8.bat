@echo off
setlocal EnableDelayedExpansion

set "PROJECT=%~dp0DiffusePBRGenerator.uproject"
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

echo Building Diffuse PBR Generator plugin for UE 5.8...
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" UnrealEditor Win64 Development -Project="%PROJECT%" -WaitMutex
exit /b %ERRORLEVEL%
