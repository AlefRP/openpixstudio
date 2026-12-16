#!/bin/sh
# Abre o Alpha Pix a partir das fontes no Linux e no macOS (par de alpha-pix.cmd):
# recompila o motor antes e solta a janela.
exec "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/tools/alphapix.sh" run "$@"
