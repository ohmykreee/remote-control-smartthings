@echo off
setlocal
set MSYSTEM=
set IDF_TOOLS_PATH=%~dp0..\tools\espressif
call "%~dp0..\tools\esp-idf-v5.5.1\export.bat" >nul 2>&1
cd /d "%~dp0"
idf.py -p %1 flash monitor
