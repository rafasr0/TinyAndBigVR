@echo off
setlocal
cd /d "%~dp0"
python scripts\run.py --preview --scene tour --size 1280 --frames 1440 --shots 1,133,373,454,675,776,1138,1440 --timeout 90
set "resultado=%errorlevel%"
if not "%resultado%"=="0" pause
exit /b %resultado%
