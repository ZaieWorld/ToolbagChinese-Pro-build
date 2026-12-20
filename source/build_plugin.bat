@echo off
setlocal
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find VC\Auxiliary\Build\vcvars64.bat`) do if not defined VCVARS set "VCVARS=%%i"
)
if not defined VCVARS (
    echo [ERROR] Visual Studio x64 C++ tools were not found.
    exit /b 1
)
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
set "OUT=%~dp0..\build\plugin"
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /O2 /W4 /EHsc /std:c++20 /utf-8 /LD "%~dp0plugin_core.cpp" /Fo:"%OUT%\plugin_core.obj" /Fe:"%OUT%\ToolbagChinesePlugin.dll" /link /IMPLIB:"%OUT%\ToolbagChinesePlugin.lib"
if errorlevel 1 exit /b 1
cl /nologo /O2 /W4 /EHsc /std:c++20 /utf-8 "%~dp0tests\simulated_install.cpp" /Fo:"%OUT%\simulated_install.obj" /Fe:"%OUT%\test_simulated_install.exe"
if errorlevel 1 exit /b 1
cl /nologo /O2 /W4 /EHsc /std:c++20 /utf-8 "%~dp0tests\test_target_selection.cpp" /Fo:"%OUT%\target_selection.obj" /Fe:"%OUT%\test_target_selection.exe"
exit /b %errorlevel%
