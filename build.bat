@echo off
setlocal
cd /d "%~dp0"

where cl.exe >nul 2>nul
if errorlevel 1 goto :find_vs
where ml64.exe >nul 2>nul
if errorlevel 1 goto :find_vs
where rc.exe >nul 2>nul
if errorlevel 1 goto :find_vs
goto :env_ready

:find_vs
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :fallback_vs

for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
)
if defined VCVARS goto :call_vcvars

:fallback_vs
for %%e in (Community Professional Enterprise BuildTools) do (
    if not defined VCVARS if exist "C:\Program Files\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat"
    if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat"
)
if defined VCVARS goto :call_vcvars

echo [ERROR] Visual Studio x64 C++ Build Tools (vcvars64.bat) not found.
echo         Install Visual Studio 2022 with x64 C++ tools and MASM,
echo         or run build.bat from an x64 Native Tools Command Prompt.
exit /b 1

:call_vcvars
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1

:env_ready
if not exist build mkdir build

echo [1/6] Assembling winmm_proxy.asm...
ml64.exe /nologo /c /Fo build\winmm_proxy.obj src\winmm_proxy.asm
if errorlevel 1 exit /b 1

echo [2/6] Compiling Mod DLL C++ sources...
cl.exe /nologo /c /std:c++17 /O2 /MT /W4 /EHsc /utf-8 /DNDEBUG /Fo:build\ ^
    src\dllmain.cpp src\mod_config.cpp src\game_symbols.cpp src\mod_core.cpp src\reimu_features.cpp
if errorlevel 1 exit /b 1

echo [3/6] Linking build\winmm.dll...
link.exe /nologo /DLL /OUT:build\winmm.dll /DEF:src\winmm.def /OPT:REF /OPT:ICF ^
    build\dllmain.obj build\mod_config.obj build\game_symbols.obj build\mod_core.obj build\reimu_features.obj build\winmm_proxy.obj ^
    kernel32.lib
if errorlevel 1 exit /b 1

copy /Y th06nc_mod.ini build\th06nc_mod.ini >nul

echo [4/6] Packing winmm.dll + icon + manifest + version info into GUI resource...
rc.exe /nologo /fo build\gui_resources.res gui\gui_resources.rc
if errorlevel 1 exit /b 1

echo [5/6] Compiling Portable GUI Manager C++ sources...
cl.exe /nologo /c /std:c++17 /O2 /MT /W4 /EHsc /utf-8 /DNDEBUG /Fo:build\ ^
    gui\gui_installer.cpp gui\gui_main.cpp
if errorlevel 1 exit /b 1

echo [6/6] Linking portable single-file build\th06nc_mod_manager.exe...
link.exe /nologo /SUBSYSTEM:WINDOWS /OUT:build\th06nc_mod_manager.exe /OPT:REF /OPT:ICF ^
    build\gui_installer.obj build\gui_main.obj build\gui_resources.res ^
    kernel32.lib user32.lib gdi32.lib gdiplus.lib dwmapi.lib ole32.lib shell32.lib advapi32.lib
if errorlevel 1 exit /b 1

echo.
echo [SUCCESS] Built:
echo   - build\winmm.dll
echo   - build\th06nc_mod.ini
echo   - build\th06nc_mod_manager.exe  (Portable single-file installer + config GUI)
endlocal
