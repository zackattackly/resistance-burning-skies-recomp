@echo off
rem Starts the updater (the game runs this when UPDATE NOW is pressed).
cd /d "%~dp0"
start "" powershell -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File "%~dp0update.ps1"
