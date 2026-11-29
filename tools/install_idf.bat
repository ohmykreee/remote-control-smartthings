@echo off
rem Install the ESP32-S3 toolchain for this project into tools\espressif.
rem Requires: ESP-IDF v5.5.1 extracted to tools\esp-idf-v5.5.1, Python + Git on PATH.
setlocal
set MSYSTEM=
set IDF_TOOLS_PATH=%~dp0espressif
cd /d "%~dp0esp-idf-v5.5.1"
if not exist install.bat (
    echo [ERROR] tools\esp-idf-v5.5.1 not found. Extract the ESP-IDF v5.5.1 release there first.
    exit /b 1
)
call install.bat esp32s3
