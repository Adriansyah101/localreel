@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"
set "OUT=..\release"
set "VER="
for /f "tokens=3" %%V in ('findstr /b /c:"#define LOCALREEL_VERSION " version.hpp') do set "VER=%%~V"
if not defined VER (
  echo [ERROR] LOCALREEL_VERSION not found in version.hpp.
  exit /b 1
)
if not exist "..\localreel.exe" (
  echo [ERROR] localreel.exe not found. Run build.bat and build.sh first.
  exit /b 1
)
set "GOT="
for /f "delims=" %%L in ('"..\localreel.exe" --version') do set "GOT=%%L"
if not "!GOT!"=="LocalReel %VER%" (
  echo [ERROR] localreel.exe reports "!GOT!" instead of "LocalReel %VER%". Run build.bat again.
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
if errorlevel 1 exit /b 1
for %%F in ("..\localreel.exe" "..\localreel" "..\localreel.html" "..\LICENSE" "README.txt") do (
  if not exist %%F (
    echo [ERROR] %%~nxF not found. Run build.bat and build.sh first.
    exit /b 1
  )
  copy /y %%F "%OUT%\" >nul || (
    echo [ERROR] Could not copy %%~nxF to release.
    exit /b 1
  )
)
if not exist "sample_video_list.xlsx" (
  echo [ERROR] sample_video_list.xlsx not found.
  exit /b 1
)
copy /y "sample_video_list.xlsx" "%OUT%\video_list.xlsx" >nul || (
  echo [ERROR] Could not copy video_list.xlsx to release.
  exit /b 1
)
set LF=^


set "SUMS=%OUT%\SHA256SUMS.txt"
if exist "%SUMS%" del "%SUMS%"
if exist "%SUMS%" (
  echo [ERROR] Could not replace SHA256SUMS.txt.
  exit /b 1
)
for %%F in (localreel.exe localreel localreel.html LICENSE README.txt video_list.xlsx) do (
  set "H="
  for /f "skip=1 delims=" %%H in ('certutil -hashfile "%OUT%\%%F" SHA256') do if not defined H set "H=%%H"
  set "H=!H: =!"
  echo !H!| findstr /r /x "[0123456789abcdef]*" >nul || set "H="
  if "!H:~63,1!"=="" set "H="
  if not "!H:~64!"=="" set "H="
  if not defined H (
    echo [ERROR] Could not compute the SHA-256 of %%F.
    exit /b 1
  )
  <nul set /p "=!H!  %%F!LF!" >>"%SUMS%"
)
set "N=0"
if exist "%SUMS%" for /f "usebackq delims=" %%L in ("%SUMS%") do set /a N+=1
if not "!N!"=="6" (
  echo [ERROR] Could not write SHA256SUMS.txt.
  exit /b 1
)
echo [INFO] Version %VER%
for %%F in ("%OUT%\*") do echo [INFO] %%~nxF: %%~zF bytes
