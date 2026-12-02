@echo off
setlocal
cd /d "%~dp0"
set "GAME_DIR=C:\Program Files (x86)\Steam\steamapps\common\th06nc"
if not "%~1"=="" set "GAME_DIR=%~1"

if not exist "%GAME_DIR%\th06nc.exe" (
    echo [ERROR] th06nc.exe not found in "%GAME_DIR%"
    echo Usage: install.bat "D:\SteamLibrary\steamapps\common\th06nc"
    exit /b 1
)
if not exist "build\winmm.dll" (
    echo [ERROR] build\winmm.dll not found. Run build.bat first.
    exit /b 1
)

copy /Y "build\winmm.dll" "%GAME_DIR%\winmm.dll" >nul
copy /Y "th06nc_mod.ini" "%GAME_DIR%\th06nc_mod.ini" >nul
if exist "%GAME_DIR%\marisa_mod.ini" del /F /Q "%GAME_DIR%\marisa_mod.ini"
if exist "%GAME_DIR%\marisa_mod.log" del /F /Q "%GAME_DIR%\marisa_mod.log"
echo [OK] Installed winmm.dll and th06nc_mod.ini to "%GAME_DIR%"
echo Launch the game normally via Steam. Check th06nc_mod.log to confirm.
endlocal
