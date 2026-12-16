@echo off
rem Compila o OpenPix Studio a partir das fontes e gera dist\OpenPixStudio-Setup-<versao>.exe.
rem Outra pasta de saida: build-installer.cmd -OutputDir C:\caminho
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\package-installer.ps1" %*
if errorlevel 1 (
    echo.
    echo Falha ao gerar o instalador do OpenPix Studio.
    pause
    exit /b 1
)
