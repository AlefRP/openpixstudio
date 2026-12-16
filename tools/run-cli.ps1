# Linha de comando do Alpha Pix a partir das fontes (ui.cli), com o motor em dia.
#   powershell -File tools/run-cli.ps1 --help
# Envoltorio: a logica esta em tools/alphapix.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'alphapix.ps1') cli @args
exit $LASTEXITCODE
