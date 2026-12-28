@echo off
setlocal
cd /d "%~dp0"
python scripts\run.py --preview --size 1280 --frames 890 --shots 3,114,225,389,660,782
set "resultado=%errorlevel%"
if not "%resultado%"=="0" pause
exit /b %resultado%
