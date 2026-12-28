@echo off
setlocal
cd /d "%~dp0"
python scripts\run.py --check
set "resultado=%errorlevel%"
pause
exit /b %resultado%
