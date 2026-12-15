@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo BUILD_EXIT=1 - Visual Studio C++ tools not found & exit /b 1)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
if not exist obj mkdir obj
cl /nologo /std:c++20 /O2 /EHsc /MT /LD overkill.cpp /I include /Fe:overkill.asi /Fo:obj\
if errorlevel 1 (echo BUILD_EXIT=1 & exit /b 1)
echo BUILD_EXIT=0
