@echo off
rem Compila o Alpha Pix a partir das fontes e gera dist\AlphaPix-Setup-<versao>.exe.
rem Outra pasta de saida: build-installer.cmd -OutputDir C:\caminho
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\package-installer.ps1" %*
if errorlevel 1 (
    echo.
    echo Falha ao gerar o instalador do Alpha Pix.
    pause
    exit /b 1
)
