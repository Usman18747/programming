@echo off
cd /d "%~dp0"
echo =========================================================
echo   Student Management System - Compile and Launch Server
echo =========================================================

set "SRC="
set "OUT="

if exist "server.cpp" (
    set "SRC=server.cpp"
    set "OUT=server.exe"
) else if exist "pflab.cpp" (
    set "SRC=pflab.cpp"
    set "OUT=pflab.exe"
) else (
    for %%f in (*.cpp) do (
        set "SRC=%%f"
        set "OUT=%%~nf.exe"
        goto :found_src
    )
)

:found_src
if "%SRC%"=="" (
    if exist "server.exe" (
        set "OUT=server.exe"
        goto :start_server
    )
    if exist "pflab.exe" (
        set "OUT=pflab.exe"
        goto :start_server
    )
    echo [Error] No server.cpp or pflab.cpp found in this folder!
    pause
    exit /b 1
)

echo Source file: %SRC%

where g++ >nul 2>nul
if %errorlevel%==0 (
    echo Compiling with g++...
    g++ "%SRC%" -lws2_32 -o "%OUT%"
    if errorlevel 1 (
        echo [Error] Compilation failed!
        pause
        exit /b 1
    )
    goto :start_server
)

if exist "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" (
    echo Compiling with Visual Studio cl.exe...
    call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
    cl /nologo /EHsc /W3 "%SRC%" ws2_32.lib /Fe:"%OUT%"
    if errorlevel 1 (
        echo [Error] Compilation failed!
        pause
        exit /b 1
    )
    if exist "*.obj" del "*.obj"
    goto :start_server
)

if exist "%OUT%" (
    echo [Notice] No compiler found; using existing %OUT%...
    goto :start_server
)

echo [Error] No C++ compiler found!
pause
exit /b 1

:start_server
start "Student Management Server" "%OUT%"
timeout /t 2 /nobreak >nul
start "" "http://127.0.0.1:8080"
echo Server started! Open http://127.0.0.1:8080 in your browser if it did not open automatically.
pause
