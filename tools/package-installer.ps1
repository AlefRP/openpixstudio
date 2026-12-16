# Gera o instalador do OpenPix Studio (OpenPixStudio-Setup-<versao>.exe), no estilo da janela do programa.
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

$OpenPixStudioApp = Join-Path $OpenPixStudioDesktopDir 'OpenPixStudio'
$OpenPixStudioInstallerWork = Join-Path $OpenPixStudioWorkDir 'installer'
$OpenPixStudioPayload = Join-Path $OpenPixStudioInstallerWork 'payload.zip'
$OpenPixStudioIcon = Join-Path $OpenPixStudioArtifactsDir 'icons/open-pix-studio.ico'
$OutputDir = [System.IO.Path]::GetFullPath($OutputDir)

Push-Location $OpenPixStudioProjectDir
try {
    $OpenPixStudioVersion = (& $OpenPixStudioPython -B -c "from ui.brand import APP_VERSION; print(APP_VERSION)").Trim()
    if ($LASTEXITCODE -ne 0 -or -not $OpenPixStudioVersion) { throw 'Unable to read the OpenPix Studio version.' }
    & $OpenPixStudioPython -B -m ui.installer --make-payload $OpenPixStudioApp --output $OpenPixStudioPayload
    if ($LASTEXITCODE -ne 0) { throw 'Unable to build the installer payload.' }
} finally {
    Pop-Location
}

$OpenPixStudioSetupName = "OpenPixStudio-Setup-$OpenPixStudioVersion"
$OpenPixStudioSetup = Join-Path $OutputDir "$OpenPixStudioSetupName.exe"
New-Item -ItemType Directory -Force $OutputDir | Out-Null
& $OpenPixStudioPython -B -m PyInstaller --noconfirm --windowed --onefile --name $OpenPixStudioSetupName `
    --paths $OpenPixStudioProjectDir --distpath $OutputDir `
    --workpath (Join-Path $OpenPixStudioInstallerWork 'build') --specpath $OpenPixStudioInstallerWork `
    --icon $OpenPixStudioIcon --add-data "$OpenPixStudioPayload;." --add-data "$OpenPixStudioProjectDir/assets;assets" `
    --add-data "$OpenPixStudioProjectDir/docs/qt-notices;licenses" `
    (Join-Path $OpenPixStudioProjectDir 'ui/installer/__main__.py')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $OpenPixStudioSetup)) { throw 'Unable to build the OpenPix Studio installer.' }
# Uma pasta com rotulo de integridade Baixo (sandboxes de ferramentas marcam assim o projeto)
# passa o rotulo ao .exe, que entao roda em integridade baixa e nao consegue gravar na pasta
# temporaria nem instalar. O instalador e um programa comum: integridade Media, a padrao.
& icacls $OpenPixStudioSetup /setintegritylevel medium | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Unable to set the installer integrity level.' }
$OpenPixStudioSetupMB = [math]::Round((Get-Item -LiteralPath $OpenPixStudioSetup).Length / 1MB, 1)
Write-Output "OpenPix Studio installer ($OpenPixStudioSetupMB MB): $OpenPixStudioSetup"
