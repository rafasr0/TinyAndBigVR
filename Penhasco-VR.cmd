@echo off
setlocal
cd /d "%~dp0"
python scripts\run.py --level 01bcliff
set "resultado=%errorlevel%"
if not "%resultado%"=="0" pause
exit /b %resultado%
