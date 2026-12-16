# Dot-source este arquivo para achar as pastas geradas sem tocar no checkout:
#   . tools/workspace-paths.sh
# Define OPENPIXSTUDIO_BUILD_DIR, OPENPIXSTUDIO_PYTHON e companhia, do mesmo calculo de ui/paths.py.
_openpixstudio_self=${BASH_SOURCE:-$0}
_openpixstudio_tools=$(CDPATH= cd -- "$(dirname -- "$_openpixstudio_self")" && pwd)
eval "$(sh "$_openpixstudio_tools/openpixstudio.sh" paths --format sh)"
unset _openpixstudio_self _openpixstudio_tools
