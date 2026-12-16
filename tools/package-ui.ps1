# Gera o aplicativo empacotado na area externa (AlphaPix.exe e alphapix-cli.exe).
#   powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1
# Envoltorio: a logica esta em tools/alphapix.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'alphapix.ps1') package @args
exit $LASTEXITCODE
