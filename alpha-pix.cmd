@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\alphapix.ps1" run %*
if errorlevel 1 pause
