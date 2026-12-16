# Dot-source este arquivo para achar as pastas geradas sem tocar no checkout:
#   . .\tools\workspace-paths.ps1
# Os caminhos vem do condutor (tools/openpixstudio.py), o mesmo calculo de ui/paths.py.
# (Sem acentos: o PowerShell 5.1 le .ps1 sem BOM como ANSI.)
$ErrorActionPreference = 'Stop'
$OpenPixStudioPreviousEncoding = [Console]::OutputEncoding
try {
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
    $env:PYTHONIOENCODING = 'utf-8'
    $OpenPixStudioAssignments = & (Join-Path $PSScriptRoot 'openpixstudio.ps1') paths --format powershell
    if ($LASTEXITCODE -ne 0) { throw 'Unable to resolve the OpenPix Studio workspace paths.' }
} finally {
    [Console]::OutputEncoding = $OpenPixStudioPreviousEncoding
}
Invoke-Expression ($OpenPixStudioAssignments -join [Environment]::NewLine)
