@echo off
setlocal DisableDelayedExpansion
rem Use a trusted MinGW-w64 GCC executable by absolute path.
rem Usage: compile_get_time_sendinput_win_wchar.bat "C:\path\to\gcc.exe"
if "%~1"=="" goto :usage
if /i not "%~1"=="%~f1" goto :usage
if /i not "%~nx1"=="gcc.exe" goto :usage
if not exist "%~f1" goto :usage
set "COMPILER=%~f1"
pushd "%~dp0" || exit /b 1
set "SRC_FILE=get_time_sendinput_win_wchar.c"
set "EXE_FILE=get_time_sendinput_win_wchar.exe"
set "TMP_FILE=get_time_sendinput_win_wchar.build.tmp.exe"
set "C_FLAGS=-Wall -Wextra -Wformat=2 -Werror=format-security -O2 -s -finput-charset=UTF-8 -fstack-protector-strong"
set "LIBS=-luser32 -lgdi32 -mwindows -Wl,--dynamicbase,--nxcompat"

echo Compiler: "%COMPILER%"
"%COMPILER%" --version
if errorlevel 1 goto :failed
echo Compiling "%SRC_FILE%" to "%EXE_FILE%"...
if exist "%TMP_FILE%" del /q "%TMP_FILE%"
if exist "%TMP_FILE%" goto :failed
"%COMPILER%" "%SRC_FILE%" %C_FLAGS% -o "%TMP_FILE%" %LIBS%
if errorlevel 1 goto :failed
if not exist "%TMP_FILE%" goto :failed
move /y "%TMP_FILE%" "%EXE_FILE%" >nul
if errorlevel 1 goto :failed
echo COMPILE SUCCESSFUL: "%EXE_FILE%"
popd
exit /b 0

:failed
if exist "%TMP_FILE%" del /q "%TMP_FILE%"
echo COMPILE FAILED. Do not release any existing executable.
popd
exit /b 1

:usage
echo ERROR: Specify the absolute path to a trusted gcc.exe.
echo Usage: compile_get_time_sendinput_win_wchar.bat "C:\path\to\gcc.exe"
exit /b 2
