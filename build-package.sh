#!/bin/sh
# Gera o pacote nativo deste sistema: .tar.gz com atalho .desktop no Linux,
# OpenPixStudio.app dentro de um .dmg no macOS.
# O par no Windows e build-installer.cmd, que gera o assistente de instalacao;
# no Linux e no macOS a instalacao e o pacote nativo, nao um assistente.
exec "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/tools/openpixstudio.sh" package "$@"
