# Abre o Alpha Pix a partir das fontes, recompilando antes o motor nativo.
#   powershell -File tools/run-ui.ps1 [arquivos...]
# Envoltorio: a logica esta em tools/alphapix.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'alphapix.ps1') run @args
exit $LASTEXITCODE
