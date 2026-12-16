# Prepara o ambiente Python e compila o motor nativo.
#   powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1
# Envoltorio: a logica esta em tools/openpixstudio.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'openpixstudio.ps1') setup @args
exit $LASTEXITCODE
