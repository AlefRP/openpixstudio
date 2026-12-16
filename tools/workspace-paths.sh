# Dot-source este arquivo para achar as pastas geradas sem tocar no checkout:
#   . tools/workspace-paths.sh
# Define ALPHAPIX_BUILD_DIR, ALPHAPIX_PYTHON e companhia, do mesmo calculo de ui/paths.py.
_alphapix_self=${BASH_SOURCE:-$0}
_alphapix_tools=$(CDPATH= cd -- "$(dirname -- "$_alphapix_self")" && pwd)
eval "$(sh "$_alphapix_tools/alphapix.sh" paths --format sh)"
unset _alphapix_self _alphapix_tools
