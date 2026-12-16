# Banco de medicao do motor: grava artifacts/bench/bench-<data>.json na area externa.
# Nao e teste e nao falha por lentidao; o numero so vale comparado com outro da mesma maquina.
#   powershell -ExecutionPolicy Bypass -File tools/bench.ps1 [-Sides 2048,4096] [-Reps 7]
# Envoltorio: a logica esta em tools/openpixstudio.py, igual nos tres sistemas.
param([string]$Sides = '2048,4096,8192', [int]$Reps = 7)
& (Join-Path $PSScriptRoot 'openpixstudio.ps1') bench --sides $Sides --reps $Reps
exit $LASTEXITCODE
