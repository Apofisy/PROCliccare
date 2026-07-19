"""PRO CLICCARE v1.1 — entry point.

Created by Apofisy with Cursor.
"""

from __future__ import annotations

# DPI awareness MUST be set before any window (HWND) is created.
from pro_cliccare.win32.dpi import init_dpi_awareness

init_dpi_awareness()

from pro_cliccare.logutil import setup_logging

setup_logging()

import logging
import os
import sys
from pathlib import Path
import tkinter as tk

from pro_cliccare.config import APP_NAME
from pro_cliccare.ui.app import ClickerUltra

log = logging.getLogger("pro_cliccare")

_LEGACY_RUN_KEY = r"Software\Microsoft\Windows\CurrentVersion\Run"
_LEGACY_STARTUP_LINK = "Pro Cliccare.lnk"


def remove_legacy_autostart() -> None:
    """Remove start-with-Windows entries left by older versions."""
    if sys.platform != "win32":
        return

    appdata = os.environ.get("APPDATA")
    if appdata:
        lnk = (
            Path(appdata)
            / "Microsoft"
            / "Windows"
            / "Start Menu"
            / "Programs"
            / "Startup"
            / _LEGACY_STARTUP_LINK
        )
        if lnk.is_file():
            try:
                lnk.unlink()
                log.info("Removed legacy Startup shortcut → %s", lnk)
            except OSError as e:
                log.debug("Legacy shortcut removal skipped: %s", e)

    try:
        import winreg

        key = winreg.OpenKey(
            winreg.HKEY_CURRENT_USER, _LEGACY_RUN_KEY, 0, winreg.KEY_SET_VALUE
        )
        try:
            winreg.DeleteValue(key, APP_NAME)
            log.info("Removed legacy registry Run entry")
        except FileNotFoundError:
            pass
        finally:
            winreg.CloseKey(key)
    except OSError as e:
        log.debug("Legacy registry cleanup skipped: %s", e)


def main() -> None:
    log.info("Starting PRO CLICCARE")
    remove_legacy_autostart()
    root = tk.Tk()

    def _tk_callback_error(exc_type, exc, tb):
        # Tkinter swallows callback errors to stderr, which is invisible
        # in a windowed exe — route them to the log instead.
        log.critical("Tk callback exception", exc_info=(exc_type, exc, tb))

    root.report_callback_exception = _tk_callback_error

    try:
        ClickerUltra(root)
        root.mainloop()
    except Exception:
        log.exception("Fatal error in main loop")
        raise
    log.info("Main loop exited normally")


if __name__ == "__main__":
    main()
