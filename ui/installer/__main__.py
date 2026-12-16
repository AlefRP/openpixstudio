"""Entrada do instalador: python -m ui.installer (o PyInstaller também parte daqui)."""

import sys

from ui.installer.wizard import main

if __name__ == "__main__":
    sys.exit(main())
