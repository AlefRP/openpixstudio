@echo off
rem Linha de comando do OpenPix Studio a partir das fontes: open-pix-studio-cli --help
setlocal
set "PYTHONDONTWRITEBYTECODE=1"
set "OPENPIXSTUDIO_PY="
for %%P in (python.exe) do if not defined OPENPIXSTUDIO_PY set "OPENPIXSTUDIO_PY=%%~$PATH:P"
if not defined OPENPIXSTUDIO_PY set "OPENPIXSTUDIO_PY=py"
"%OPENPIXSTUDIO_PY%" "%~dp0tools\openpixstudio.py" cli %*
exit /b %ERRORLEVEL%
