# PyInstaller: um pacote com duas entradas que dividem as mesmas bibliotecas,
# OpenPixStudio (janela) e openpixstudio-cli (console, especificacao/20). No macOS as duas
# entram num OpenPixStudio.app. Chamado por tools/openpixstudio.py, que passa os caminhos
# pelo ambiente (OPENPIXSTUDIO_PROJECT_DIR, OPENPIXSTUDIO_BUILD_DIR, OPENPIXSTUDIO_ICON).
import os
import re
import sys

project = os.environ["OPENPIXSTUDIO_PROJECT_DIR"]
library = ("openpixstudio_native.dll" if sys.platform == "win32"
           else "openpixstudio_native.dylib" if sys.platform == "darwin"
           else "openpixstudio_native.so")
native = os.path.join(os.environ["OPENPIXSTUDIO_BUILD_DIR"], "src", "bridge", library)
# O Linux nao usa icone no executavel; o atalho .desktop aponta para o PNG.
icon = os.environ.get("OPENPIXSTUDIO_ICON") if sys.platform in ("win32", "darwin") else None
version = re.search(r'APP_VERSION\s*=\s*"([^"]+)"',
                    open(os.path.join(project, "ui", "brand.py"), encoding="utf-8").read())[1]

common = dict(
    pathex=[project],
    binaries=[(native, ".")],
    datas=[(os.path.join(project, "assets"), "assets"),
           (os.path.join(project, "docs", "qt-notices"), "licenses")],
)
gui = Analysis([os.path.join(project, "ui", "main.py")], **common)
cli = Analysis([os.path.join(project, "ui", "cli.py")], **common)
gui_exe = EXE(PYZ(gui.pure), gui.scripts, [], exclude_binaries=True, name="OpenPixStudio", console=False, icon=icon)
cli_exe = EXE(PYZ(cli.pure), cli.scripts, [], exclude_binaries=True, name="openpixstudio-cli", console=True, icon=icon)
collected = COLLECT(gui_exe, cli_exe, gui.binaries + cli.binaries, gui.datas + cli.datas, name="OpenPixStudio")

if sys.platform == "darwin":
    # Aplicativo de verdade: nome exibido, versao, tela Retina e os arquivos que ele abre.
    BUNDLE(
        collected,
        name="OpenPixStudio.app",
        icon=icon,
        bundle_identifier="com.openpixstudio.studio",
        version=version,
        info_plist={
            "CFBundleName": "OpenPix Studio",
            "CFBundleDisplayName": "OpenPix Studio",
            "CFBundleShortVersionString": version,
            "CFBundleVersion": version,
            "NSHighResolutionCapable": True,
            # O PyInstaller herda `console` do ultimo EXE do COLLECT (a openpixstudio-cli) e
            # marcaria o pacote como programa de fundo: sem icone na Dock e sem barra de
            # menus. A janela e o programa principal do .app.
            "LSBackgroundOnly": False,
            "LSMinimumSystemVersion": "11.0",
            "CFBundleDocumentTypes": [
                {
                    "CFBundleTypeName": "Projeto do OpenPix Studio",
                    "CFBundleTypeRole": "Editor",
                    "LSHandlerRank": "Owner",
                    "LSItemContentTypes": ["com.openpixstudio.project"],
                    "CFBundleTypeExtensions": ["opx", "apx", "phx"],
                },
                {
                    "CFBundleTypeName": "Imagem",
                    "CFBundleTypeRole": "Editor",
                    "LSHandlerRank": "Alternate",
                    "LSItemContentTypes": ["public.png", "public.jpeg", "public.tiff", "com.compuserve.gif"],
                },
            ],
            "UTExportedTypeDeclarations": [
                {
                    "UTTypeIdentifier": "com.openpixstudio.project",
                    "UTTypeDescription": "Projeto do OpenPix Studio",
                    "UTTypeConformsTo": ["public.data"],
                    "UTTypeTagSpecification": {"public.filename-extension": ["opx", "apx", "phx"]},
                }
            ],
        },
    )
