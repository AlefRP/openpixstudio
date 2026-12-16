# Linha de comando do OpenPix Studio a partir das fontes (ui.cli), com o motor em dia.
#   powershell -File tools/run-cli.ps1 --help
# Envoltorio: a logica esta em tools/openpixstudio.py, igual nos tres sistemas.
& (Join-Path $PSScriptRoot 'openpixstudio.ps1') cli @args
exit $LASTEXITCODE
