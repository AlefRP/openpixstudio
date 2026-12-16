#!/bin/sh
# Linha de comando do OpenPix Studio a partir das fontes, com o motor em dia
# (par de open-pix-studio-cli.cmd):  ./open-pix-studio-cli.sh --help
exec "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/tools/openpixstudio.sh" cli "$@"
