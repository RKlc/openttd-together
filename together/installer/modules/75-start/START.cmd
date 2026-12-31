@echo off
rem Starts OpenTTD Together with the settings and the saved games of this folder, as the icon on the desktop does.
rem From a command line, whatever stands behind START.cmd goes to the game: START.cmd -v win32-opengl
cd /d "%~dp0"
if not exist openttd-together.exe (
  echo The game is not complete. Start the setup file once more.
  pause
  exit /b 1
)
start "OpenTTD Together" "%~dp0openttd-together.exe" -X -c "%~dp0openttd.cfg" %*
