@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Download_Libraries.ps1"
if errorlevel 1 (
  echo Download failed. See error above or use manual links in START_HERE.md.
) else (
  echo All three pinned library ZIPs downloaded and packaged.
)
pause
