# Envoltorio fino do condutor tools/alphapix.py: so acha o Python e repassa os
# argumentos. Toda a logica de preparar, compilar, verificar e empacotar esta la,
# igual nos tres sistemas. (Sem acentos: o PowerShell 5.1 le .ps1 sem BOM como ANSI.)
#   powershell -ExecutionPolicy Bypass -File tools/alphapix.ps1 --help
$ErrorActionPreference = 'Stop'
$AlphaPixConductor = Join-Path $PSScriptRoot 'alphapix.py'
$AlphaPixLauncher = $null
$AlphaPixLauncherArgs = @()
if (Get-Command python -ErrorAction SilentlyContinue) {
    $AlphaPixLauncher = 'python'
} elseif (Get-Command py -ErrorAction SilentlyContinue) {
    $AlphaPixLauncher = 'py'
    $AlphaPixLauncherArgs = @('-3')
} elseif (Get-Command python3 -ErrorAction SilentlyContinue) {
    $AlphaPixLauncher = 'python3'
}
if (-not $AlphaPixLauncher) { throw 'Python 3 was not found on PATH.' }
# 'Continue' durante o programa externo: no PowerShell 5.1 texto em stderr viraria excecao.
$ErrorActionPreference = 'Continue'
& $AlphaPixLauncher @AlphaPixLauncherArgs $AlphaPixConductor @args
exit $LASTEXITCODE
