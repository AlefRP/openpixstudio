# Verificacao completa antes de entregar uma mudanca: fronteiras, build com avisos
# como erro, testes nativos (Release e Debug) e testes da interface Qt.
#   powershell -ExecutionPolicy Bypass -File tools/check.ps1
# Envoltorio: a logica esta em tools/alphapix.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'alphapix.ps1') check @args
exit $LASTEXITCODE
