#!/bin/sh
# Abre o OpenPix Studio a partir das fontes no Linux e no macOS (par de open-pix-studio.cmd):
# recompila o motor antes e solta a janela.
exec "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/tools/openpixstudio.sh" run "$@"
