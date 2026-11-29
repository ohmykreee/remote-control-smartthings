@echo off
rem Enter a shell with ESP-IDF v5.5.1 + the project-local toolchain.
setlocal
set MSYSTEM=
set IDF_TOOLS_PATH=%~dp0espressif
call "%~dp0esp-idf-v5.5.1\export.bat"
