@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-TextureRemaster.ps1"
exit /b %ERRORLEVEL%
