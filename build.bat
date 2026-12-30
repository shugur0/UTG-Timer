@echo off
setlocal
echo =======================================================
echo   UTG Timer v23 - Standalone Desktop App Builder
echo =======================================================
echo.

where g++ >nul 2>&1
if %ERRORLEVEL%==0 goto :BUILD_MINGW

where cl >nul 2>&1
if %ERRORLEVEL%==0 goto :BUILD_MSVC

echo [ERROR] Neither MinGW (g++) nor Visual Studio (cl) was found in PATH.
echo Install MSYS2 / WinLibs MinGW-w64 or open a "Developer Command Prompt for VS" and run build.bat again.
pause
exit /b 1

:BUILD_MINGW
echo [1/2] Detected MinGW g++ - compiling icon resource...
set RES_OBJ=
if exist utg_timer.rc (
    where windres >nul 2>&1
    if %ERRORLEVEL%==0 (
        windres utg_timer.rc -O coff -o utg_timer.res
        if %ERRORLEVEL%==0 set RES_OBJ=utg_timer.res
    )
)

echo [2/2] Building standalone UTG Timer GUI app (no console window)...
g++ -O2 -std=c++17 -mwindows -static utg_timer.cpp %RES_OBJ% -o utg_timer.exe -ld3d11 -ldxgi -lgdi32 -luser32 -lwinmm
if %ERRORLEVEL% neq 0 (
    echo.
    echo [FAILED] Build failed with errors above.
    pause
    exit /b 1
)
if exist utg_timer.res del utg_timer.res >nul 2>&1
echo.
echo [SUCCESS] Built standalone utg_timer.exe (UTG Browser Desktop App)!
echo You can send utg_timer.exe directly to friends - zero DLLs needed.
pause
exit /b 0

:BUILD_MSVC
echo [1/2] Detected MSVC cl - compiling icon resource...
set RES_OBJ=
if exist utg_timer.rc (
    where rc >nul 2>&1
    if %ERRORLEVEL%==0 (
        rc /nologo /fo utg_timer.res utg_timer.rc
        if %ERRORLEVEL%==0 set RES_OBJ=utg_timer.res
    )
)

echo [2/2] Building standalone UTG Timer GUI app (no console window)...
cl /nologo /O2 /EHsc /std:c++17 /MT utg_timer.cpp %RES_OBJ% /Fe:utg_timer.exe /link /SUBSYSTEM:WINDOWS d3d11.lib dxgi.lib gdi32.lib user32.lib winmm.lib
if %ERRORLEVEL% neq 0 (
    echo.
    echo [FAILED] Build failed with errors above.
    pause
    exit /b 1
)
if exist utg_timer.obj del utg_timer.obj >nul 2>&1
if exist utg_timer.res del utg_timer.res >nul 2>&1
echo.
echo [SUCCESS] Built standalone utg_timer.exe (UTG Browser Desktop App)!
echo You can send utg_timer.exe directly to friends - zero DLLs needed.
pause
exit /b 0
