@echo off
rem Resistance: Burning Skies PC port: double-click to install (no administrator rights needed for the port itself).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
if errorlevel 1 pause
