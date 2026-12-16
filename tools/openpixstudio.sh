#!/bin/sh
# Envoltorio fino do condutor tools/openpixstudio.py no Linux e no macOS.
#   tools/openpixstudio.sh --help
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
for candidate in python3 python; do
    if command -v "$candidate" >/dev/null 2>&1; then
        exec "$candidate" "$dir/openpixstudio.py" "$@"
    fi
done
echo "OpenPix Studio: Python 3 nao encontrado no PATH." >&2
exit 1
