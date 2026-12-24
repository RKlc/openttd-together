@echo off
title OpenTTD Together - remove older games
if not exist "%~dp0files\remove-old.ps1" (
  echo.
  echo  This file was started from inside the zip.
  echo  Close this window. Right-click the zip and choose "Extract All...".
  echo  Then start REMOVE-OLD.cmd in the new folder.
  echo.
  pause
  exit /b 1
)
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0files\remove-old.ps1" %*
echo.
pause
