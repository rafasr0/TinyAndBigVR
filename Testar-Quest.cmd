@echo off
setlocal
cd /d "%~dp0"
python scripts\quest.py
set "resultado=%errorlevel%"
pause
exit /b %resultado%
