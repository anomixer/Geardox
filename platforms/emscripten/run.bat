@echo off
setlocal
cd /d "%~dp0"

where py >nul 2>nul
if %errorlevel%==0 (
  py serve.py %*
  goto :eof
)

where python >nul 2>nul
if %errorlevel%==0 (
  python serve.py %*
  goto :eof
)

echo Python was not found. Install Python 3 or run this from a shell with python on PATH.
exit /b 1
