@echo off
setlocal
cd /d "%~dp0"
where cl >nul 2>&1
if errorlevel 1 goto :findvs
cl 2>&1 | findstr /i /c:"x64" >nul
if not errorlevel 1 goto :build

:findvs
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :nomsvc
set "VSDIR="
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%I"
if not defined VSDIR goto :nomsvc
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto :nomsvc

:build
set "OBJ=%TEMP%\localreel-build"
if not exist "%OBJ%" mkdir "%OBJ%"
if errorlevel 1 goto :fail
rc /nologo /fo "%OBJ%\localreel.res" localreel.rc
if errorlevel 1 goto :fail
cl /nologo /std:c++20 /O1 /MT /EHsc /W4 /WX /utf-8 /permissive- /Gy /Gw /GL ^
  main.cpp util.cpp xlsx.cpp stealth.cpp catalog.cpp subtitle.cpp server.cpp update.cpp os_win.cpp gui_win.cpp "%OBJ%\localreel.res" ^
  /Fo"%OBJ%\\" /Fe"..\localreel.exe" ^
  /link /LTCG /OPT:REF /OPT:ICF ws2_32.lib iphlpapi.lib ole32.lib oleaut32.lib shell32.lib ^
  user32.lib gdi32.lib comctl32.lib dwmapi.lib uxtheme.lib ^
  /MANIFEST:EMBED /MANIFESTDEPENDENCY:"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'"
if errorlevel 1 goto :fail
for %%F in ("..\localreel.exe") do echo [INFO] localreel.exe: %%~zF bytes
exit /b 0

:fail
echo [ERROR] Build failed.
exit /b 1

:nomsvc
echo [ERROR] MSVC (Visual Studio Build Tools, C++ x64 component) not found.
exit /b 1
