# Gera o instalador do Alpha Pix (AlphaPix-Setup-<versao>.exe), no estilo da janela do programa.
#   build-installer.cmd  (na raiz)  ou  powershell -ExecutionPolicy Bypass -File tools/package-installer.ps1
# 1) prepara o ambiente, compila o motor e empacota o aplicativo (package-ui.ps1); 2) compacta a
# pasta empacotada no pacote do instalador; 3) gera um executavel unico com a janela do instalador
# e o pacote dentro. Somente o instalador final vai para -OutputDir (padrao: dist/ do repositorio,
# ignorada pelo git); build, ambiente e pacote intermediario ficam na area externa.
# Mensagens em ASCII: o PowerShell 5.1 le .ps1 sem BOM como ANSI.
param(
    [string]$OutputDir = (Join-Path (Split-Path -Parent $PSScriptRoot) 'dist')
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'workspace-paths.ps1')
& (Join-Path $PSScriptRoot 'package-ui.ps1')

$AlphaPixApp = Join-Path $AlphaPixDesktopDir 'AlphaPix'
$AlphaPixInstallerWork = Join-Path $AlphaPixWorkDir 'installer'
$AlphaPixPayload = Join-Path $AlphaPixInstallerWork 'payload.zip'
$AlphaPixIcon = Join-Path $AlphaPixArtifactsDir 'icons/alpha-pix.ico'
$OutputDir = [System.IO.Path]::GetFullPath($OutputDir)

Push-Location $AlphaPixProjectDir
try {
    $AlphaPixVersion = (& $AlphaPixPython -B -c "from ui.brand import APP_VERSION; print(APP_VERSION)").Trim()
    if ($LASTEXITCODE -ne 0 -or -not $AlphaPixVersion) { throw 'Unable to read the Alpha Pix version.' }
    & $AlphaPixPython -B -m ui.installer --make-payload $AlphaPixApp --output $AlphaPixPayload
    if ($LASTEXITCODE -ne 0) { throw 'Unable to build the installer payload.' }
} finally {
    Pop-Location
}

$AlphaPixSetupName = "AlphaPix-Setup-$AlphaPixVersion"
$AlphaPixSetup = Join-Path $OutputDir "$AlphaPixSetupName.exe"
New-Item -ItemType Directory -Force $OutputDir | Out-Null
& $AlphaPixPython -B -m PyInstaller --noconfirm --windowed --onefile --name $AlphaPixSetupName `
    --paths $AlphaPixProjectDir --distpath $OutputDir `
    --workpath (Join-Path $AlphaPixInstallerWork 'build') --specpath $AlphaPixInstallerWork `
    --icon $AlphaPixIcon --add-data "$AlphaPixPayload;." --add-data "$AlphaPixProjectDir/assets;assets" `
    --add-data "$AlphaPixProjectDir/docs/qt-notices;licenses" `
    (Join-Path $AlphaPixProjectDir 'ui/installer/__main__.py')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $AlphaPixSetup)) { throw 'Unable to build the Alpha Pix installer.' }
# Uma pasta com rotulo de integridade Baixo (sandboxes de ferramentas marcam assim o projeto)
# passa o rotulo ao .exe, que entao roda em integridade baixa e nao consegue gravar na pasta
# temporaria nem instalar. O instalador e um programa comum: integridade Media, a padrao.
& icacls $AlphaPixSetup /setintegritylevel medium | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Unable to set the installer integrity level.' }
$AlphaPixSetupMB = [math]::Round((Get-Item -LiteralPath $AlphaPixSetup).Length / 1MB, 1)
Write-Output "Alpha Pix installer ($AlphaPixSetupMB MB): $AlphaPixSetup"
