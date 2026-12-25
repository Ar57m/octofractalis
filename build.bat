@echo off
setlocal
cd /d "%~dp0"
set "preset=release"
set "native=OFF"
set "fetch=ON"
set "package=OFF"
if not defined JOBS set "JOBS=2"
:args
if "%~1"=="" goto build
if /I "%~1"=="--cli" (set "preset=cli"&goto next)
if /I "%~1"=="--tests" (set "preset=test"&goto next)
if /I "%~1"=="--offline" (set "fetch=OFF"&goto next)
if /I "%~1"=="--native" (set "native=ON"&goto next)
if /I "%~1"=="--portable" (set "native=OFF"&goto next)
if /I "%~1"=="--package" (set "package=ON"&goto next)
if /I "%~1"=="--help" (echo Usage: build.bat [--cli^|--tests] [--portable^|--native] [--offline] [--package]&exit /b 0)
echo Unknown option: %~1
exit /b 1
:next
shift
goto args
:build
if "%package%"=="ON" if "%preset%"=="test" (echo --tests and --package are separate operations&exit /b 1)
set "build=build\%preset%"
if "%native%"=="ON" set "build=%build%-native"
if "%package%"=="ON" set "build=%build%-package"
cmake --preset %preset% -B "%build%" -DOCTO_NATIVE=%native% -DOCTO_FETCH_DEPS=%fetch% -DOCTO_PACKAGE=%package% || exit /b 1
cmake --build "%build%" --config Release --parallel %JOBS% || exit /b 1
if "%package%"=="ON" (cpack --config "%build%\CPackConfig.cmake" -C Release || exit /b 1)
echo Executables: %build%\bin
