"""Process DPI awareness and Tk scaling helpers.

Must be initialized before any HWND is created (before tk.Tk()).
"""

from __future__ import annotations

import logging
import sys
from typing import Any

log = logging.getLogger("pro_cliccare.dpi")

_DPI_READY = False

# Windows DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
_PER_MONITOR_V2 = -4


def init_dpi_awareness() -> None:
    """Enable per-monitor DPI awareness (V2 when available). Idempotent."""
    global _DPI_READY
    if _DPI_READY or sys.platform != "win32":
        return
    try:
        import ctypes

        # Prefer Per-Monitor V2 (Windows 10 1703+)
        try:
            if ctypes.windll.user32.SetProcessDpiAwarenessContext(
                ctypes.c_void_p(_PER_MONITOR_V2)
            ):
                _DPI_READY = True
                log.info("DPI awareness: PerMonitorV2")
                return
        except Exception:
            pass
        try:
            # PROCESS_PER_MONITOR_DPI_AWARE = 2
            ctypes.windll.shcore.SetProcessDpiAwareness(2)
            _DPI_READY = True
            log.info("DPI awareness: PerMonitor")
            return
        except Exception:
            pass
        try:
            ctypes.windll.user32.SetProcessDPIAware()
            _DPI_READY = True
            log.info("DPI awareness: System")
        except Exception as e:
            log.warning("DPI awareness setup failed: %s", e)
    except Exception as e:
        log.warning("DPI init error: %s", e)


def get_window_dpi(win: Any) -> int:
    """Return DPI for the monitor currently hosting the window."""
    if sys.platform != "win32":
        return 96
    try:
        import ctypes

        hwnd_str = win.wm_frame()
        if hwnd_str:
            hwnd = int(hwnd_str, 16)
            dpi = int(ctypes.windll.user32.GetDpiForWindow(hwnd))
            if dpi > 0:
                return dpi
    except Exception:
        pass
    try:
        dpi = int(ctypes.windll.user32.GetDpiForSystem())
        if dpi > 0:
            return dpi
    except Exception:
        pass
    return 96


def apply_tk_dpi(root: Any, dpi: int) -> float:
    """Apply Tk point scaling for the given DPI. Returns scale vs 96 DPI."""
    dpi = max(72, int(dpi))
    try:
        root.tk.call("tk", "scaling", dpi / 72.0)
    except Exception as e:
        log.debug("tk scaling failed: %s", e)
    return dpi / 96.0
