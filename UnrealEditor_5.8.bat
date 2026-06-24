@echo off
setlocal EnableDelayedExpansion

set "PROJECT=%~dp0DiffusePBRGenerator.uproject"
set "UE_EDITOR="
set "UE_ROOT="

for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.8" /v InstalledDirectory 2^>nul') do set "UE_ROOT=%%B"
if not defined UE_ROOT (
  for /f "tokens=2,*" %%A in ('reg query "HKCU\SOFTWARE\EpicGames\Unreal Engine\5.8" /v InstalledDirectory 2^>nul') do set "UE_ROOT=%%B"
)
if not defined UE_ROOT (
  if exist "E:\Unreal\git\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" set "UE_ROOT=E:\Unreal\git\UE_5.8"
)
if not defined UE_ROOT (
  if exist "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" set "UE_ROOT=C:\Program Files\Epic Games\UE_5.8"
)
if not defined UE_ROOT (
  if exist "E:\Unreal\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" set "UE_ROOT=E:\Unreal\UE_5.8"
)

if defined UE_ROOT (
  set "UE_EDITOR=!UE_ROOT!\Engine\Binaries\Win64\UnrealEditor.exe"
)

if not exist "%UE_EDITOR%" (
  echo Could not find Unreal Editor 5.8.
  echo Install UE 5.8 from Epic Games Launcher or set UE_ROOT to your engine folder.
  exit /b 1
)

echo Launching UE 5.8 Editor...
echo Project: %PROJECT%
start "" "%UE_EDITOR%" "%PROJECT%"
exit /b 0
