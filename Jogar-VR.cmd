@echo off
setlocal
cd /d "%~dp0"
python scripts\run.py --menu
set "resultado=%errorlevel%"
if not "%resultado%"=="0" pause
exit /b %resultado%
