@echo off
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup.ps1" -Mode app %*
if errorlevel 1 (
  pause
  exit /b 1
)
