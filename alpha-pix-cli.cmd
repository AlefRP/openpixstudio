@echo off
rem Linha de comando do Alpha Pix a partir das fontes: alpha-pix-cli --help
setlocal
set "PYTHONDONTWRITEBYTECODE=1"
set "ALPHAPIX_PY="
for %%P in (python.exe) do if not defined ALPHAPIX_PY set "ALPHAPIX_PY=%%~$PATH:P"
if not defined ALPHAPIX_PY set "ALPHAPIX_PY=py"
"%ALPHAPIX_PY%" "%~dp0tools\alphapix.py" cli %*
exit /b %ERRORLEVEL%
