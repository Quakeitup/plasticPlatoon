@echo off
setlocal
cd /d "%~dp0"
set "ARGS="
if not exist "baseq2\config.cfg" set "ARGS=+set skin soldier/green"
quake2.exe -portable -datadir "%~dp0." %ARGS% %*
