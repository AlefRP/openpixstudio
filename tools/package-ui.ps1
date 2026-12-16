# Gera o aplicativo empacotado na area externa (OpenPixStudio.exe e openpixstudio-cli.exe).
#   powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1
# Envoltorio: a logica esta em tools/openpixstudio.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'openpixstudio.ps1') package @args
exit $LASTEXITCODE
