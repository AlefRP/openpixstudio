#!/bin/sh
# Linha de comando do Alpha Pix a partir das fontes, com o motor em dia
# (par de alpha-pix-cli.cmd):  ./alpha-pix-cli.sh --help
exec "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/tools/alphapix.sh" cli "$@"
