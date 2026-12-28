@echo off
:: Please save as GBK
setlocal

set "ROOT=%~dp0"
if "%~1"=="" goto :run_debug
if /I "%~1"=="release" goto :run_release
echo Usage: build.bat [release]
exit /b 2

:run_debug
set "MODE=debug"
goto :run

:run_release
set "MODE=release"

:run
"%ROOT%CCMake\windows_amd64\ccmake.exe" -C "%ROOT%." -c "CCMake/build_files/windows_amd64.mc" -f "CCMake/build_files/build.mk" -D "build_mode=%MODE%"
exit /b %errorlevel%
