# Envoltorio fino do condutor tools/openpixstudio.py: so acha o Python e repassa os
# argumentos. Toda a logica de preparar, compilar, verificar e empacotar esta la,
# igual nos tres sistemas. (Sem acentos: o PowerShell 5.1 le .ps1 sem BOM como ANSI.)
#   powershell -ExecutionPolicy Bypass -File tools/openpixstudio.ps1 --help
$ErrorActionPreference = 'Stop'
$OpenPixStudioConductor = Join-Path $PSScriptRoot 'openpixstudio.py'
$OpenPixStudioLauncher = $null
$OpenPixStudioLauncherArgs = @()
if (Get-Command python -ErrorAction SilentlyContinue) {
    $OpenPixStudioLauncher = 'python'
} elseif (Get-Command py -ErrorAction SilentlyContinue) {
    $OpenPixStudioLauncher = 'py'
    $OpenPixStudioLauncherArgs = @('-3')
} elseif (Get-Command python3 -ErrorAction SilentlyContinue) {
    $OpenPixStudioLauncher = 'python3'
}
if (-not $OpenPixStudioLauncher) { throw 'Python 3 was not found on PATH.' }
# 'Continue' durante o programa externo: no PowerShell 5.1 texto em stderr viraria excecao.
$ErrorActionPreference = 'Continue'
& $OpenPixStudioLauncher @OpenPixStudioLauncherArgs $OpenPixStudioConductor @args
exit $LASTEXITCODE
