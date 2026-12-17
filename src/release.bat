@echo off
setlocal
cd /d "%~dp0"
set "OUT=..\release"
if not exist "%OUT%" mkdir "%OUT%"
for %%F in ("..\localreel.exe" "..\localreel" "..\localreel.html" "README.txt") do (
  if not exist %%F (
    echo [ERROR] %%~nxF not found. Run build.bat and build.sh first.
    exit /b 1
  )
  copy /y %%F "%OUT%\" >nul
)
if not exist "sample_video_list.xlsx" (
  echo [ERROR] sample_video_list.xlsx not found.
  exit /b 1
)
copy /y "sample_video_list.xlsx" "%OUT%\video_list.xlsx" >nul
for %%F in ("%OUT%\*") do echo [INFO] %%~nxF: %%~zF bytes
