@echo off
setlocal
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find VC\Auxiliary\Build\vcvars64.bat`) do if not defined VCVARS set "VCVARS=%%i"
)
if not defined VCVARS exit /b 1
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
set "OUT=%~dp0..\build\plugin"
set "ZYDIS=%~dp0..\upstream\third_party\zydis"
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /O2 /TC /DZYDIS_STATIC_BUILD /I"%ZYDIS%" /c "%ZYDIS%\Zydis.c" /Fo:"%OUT%\zydis.obj"
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /std:c++20 /utf-8 /DZYDIS_STATIC_BUILD /I"%ZYDIS%" "%~dp0inspect_host.cpp" "%OUT%\zydis.obj" /Fo:"%OUT%\inspect_host.obj" /Fe:"%OUT%\inspect_host.exe"
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHa /std:c++20 /utf-8 /DZYDIS_STATIC_BUILD /I"%ZYDIS%" "%~dp0tests\runtime.cpp" "%OUT%\zydis.obj" /Fo:"%OUT%\runtime_test.obj" /Fe:"%OUT%\runtime_test.exe"
exit /b %errorlevel%
