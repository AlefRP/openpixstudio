# Abre o OpenPix Studio a partir das fontes, recompilando antes o motor nativo.
#   powershell -File tools/run-ui.ps1 [arquivos...]
# Envoltorio: a logica esta em tools/openpixstudio.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'openpixstudio.ps1') run @args
exit $LASTEXITCODE
