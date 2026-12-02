@echo off
setlocal
set "GAME_DIR=C:\Program Files (x86)\Steam\steamapps\common\th06nc"
if not "%~1"=="" set "GAME_DIR=%~1"

if not exist "%GAME_DIR%\th06nc.exe" (
    echo [ERROR] th06nc.exe not found in "%GAME_DIR%"
    echo Usage: uninstall.bat "D:\SteamLibrary\steamapps\common\th06nc"
    exit /b 1
)

if exist "%GAME_DIR%\winmm.dll" del /F /Q "%GAME_DIR%\winmm.dll"
if exist "%GAME_DIR%\th06nc_mod.ini" del /F /Q "%GAME_DIR%\th06nc_mod.ini"
if exist "%GAME_DIR%\th06nc_mod.log" del /F /Q "%GAME_DIR%\th06nc_mod.log"
if exist "%GAME_DIR%\marisa_mod.ini" del /F /Q "%GAME_DIR%\marisa_mod.ini"
if exist "%GAME_DIR%\marisa_mod.log" del /F /Q "%GAME_DIR%\marisa_mod.log"
if exist "%GAME_DIR%\marisa_homing.ini" del /F /Q "%GAME_DIR%\marisa_homing.ini"
if exist "%GAME_DIR%\marisa_homing.log" del /F /Q "%GAME_DIR%\marisa_homing.log"
echo [OK] Uninstalled Mod files from "%GAME_DIR%"
endlocal
