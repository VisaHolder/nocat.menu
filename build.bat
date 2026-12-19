@echo off
rem Builds nocat.menu: double-click. Needs MSYS2 with g++ (see README.md); set MSYS2 if it isn't in C:\msys64.
setlocal
cd /d "%~dp0"
if "%MSYS2%"=="" set "MSYS2=C:\msys64"
if not exist "%MSYS2%\usr\bin\sh.exe" echo MSYS2 was not found in %MSYS2%. See "Build" in README.md. & pause & exit /b 1
set "PATH=%MSYS2%\mingw64\bin;%MSYS2%\usr\bin;%PATH%"
sh build.sh
set "R=%errorlevel%"
pause
exit /b %R%
