@echo off
rem Packs the logs, the crash report and the newest saved games of this game into one zip on the desktop. It changes nothing in the game.
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0send-log.ps1" %*
if errorlevel 1 pause
