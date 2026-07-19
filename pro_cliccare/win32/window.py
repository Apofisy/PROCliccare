"""Window styling, drag, and display affinity."""

from __future__ import annotations

import ctypes
import logging
import sys
import tkinter as tk
from typing import Callable

from pro_cliccare.win32.mouse import (
    GWL_STYLE,
    WDA_EXCLUDEFROMCAPTURE,
    WDA_NONE,
    user32,
)

log = logging.getLogger("pro_cliccare.window")

_MONITOR_DEFAULTTOPRIMARY = 1


def get_work_area_height(win: tk.Tk | tk.Toplevel, *, margin: int = 48) -> int | None:
    """Return max usable window height on the monitor hosting *win* (pixels)."""
    if sys.platform != "win32" or user32 is None:
        try:
            win.update_idletasks()
            return max(200, int(win.winfo_screenheight()) - margin)
        except Exception:
            return None
    try:
        import ctypes
        from ctypes import wintypes

        hwnd = _hwnd(win)
        if not hwnd:
            return None

        class RECT(ctypes.Structure):
            _fields_ = [
                ("left", wintypes.LONG),
                ("top", wintypes.LONG),
                ("right", wintypes.LONG),
                ("bottom", wintypes.LONG),
            ]

        class MONITORINFO(ctypes.Structure):
            _fields_ = [
                ("cbSize", wintypes.DWORD),
                ("rcMonitor", RECT),
                ("rcWork", RECT),
                ("dwFlags", wintypes.DWORD),
            ]

        mi = MONITORINFO()
        mi.cbSize = ctypes.sizeof(MONITORINFO)
        hmon = user32.MonitorFromWindow(hwnd, _MONITOR_DEFAULTTOPRIMARY)
        if not hmon or not user32.GetMonitorInfoW(hmon, ctypes.byref(mi)):
            return None
        return max(200, int(mi.rcWork.bottom - mi.rcWork.top) - margin)
    except Exception as e:
        log.debug("get_work_area_height failed: %s", e)
        return None


def _hwnd(win: tk.Tk | tk.Toplevel) -> int | None:
    """Return the native Win32 window handle for a Tk window, or None."""
    try:
        hwnd_str = win.wm_frame()
        if not hwnd_str:
            return None
        return int(hwnd_str, 16)
    except Exception:
        return None


def set_icon(win: tk.Tk | tk.Toplevel, get_resource_path) -> None:
    """Set the window icon from favicon.ico (Windows) or favicon.png."""
    import os

    try:
        ico_p = get_resource_path("favicon.ico")
        png_p = get_resource_path("favicon.png")
        if sys.platform == "win32" and os.path.exists(ico_p):
            win.iconbitmap(ico_p)
        elif os.path.exists(png_p):
            img = tk.PhotoImage(file=png_p)
            win.iconphoto(True, img)
            win._icon_ref = img  # prevent GC
    except Exception as e:
        log.debug("set_icon failed: %s", e)


def remove_borders(win: tk.Tk | tk.Toplevel) -> None:
    """Strip the native caption and border for a custom borderless window."""
    if sys.platform != "win32" or user32 is None:
        return
    try:
        win.update_idletasks()
        hwnd = _hwnd(win)
        if not hwnd:
            return
        style = user32.GetWindowLongW(hwnd, GWL_STYLE)
        if style == 0:
            return
        # Clear WS_CAPTION (0x00C00000) and WS_THICKFRAME (0x00040000).
        user32.SetWindowLongW(hwnd, GWL_STYLE, style & ~0x00C00000 & ~0x00040000)
        # 0x0027 = SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED:
        # keep position/size/z-order, just re-apply the new frame style.
        user32.SetWindowPos(hwnd, 0, 0, 0, 0, 0, 0x0027)
    except Exception as e:
        log.debug("remove_borders failed: %s", e)


def apply_affinity(win: tk.Tk | tk.Toplevel, enabled: bool) -> None:
    """Hide or show the window in screen-capture tools."""
    if sys.platform != "win32" or user32 is None:
        return
    try:
        hwnd = _hwnd(win)
        if not hwnd:
            return
        flag = WDA_EXCLUDEFROMCAPTURE if enabled else WDA_NONE
        res = user32.SetWindowDisplayAffinity(hwnd, flag)
        if res == 0:
            log.warning("SetWindowDisplayAffinity failed: %s", ctypes.WinError())
        else:
            log.debug("SetWindowDisplayAffinity %s", "ON" if enabled else "OFF")
    except Exception as e:
        log.warning("Affinity exception: %s", e)


def bind_window_drag(
    title_widget: tk.Widget,
    win: tk.Tk | tk.Toplevel,
    *,
    logger: logging.Logger | None = None,
    can_start: Callable[[tk.Event], bool] | None = None,
    on_start: Callable[[tk.Event], None] | None = None,
    on_end: Callable[[], None] | None = None,
) -> None:
    """Move a custom-title window using Tk geometry (safe with borderless Win32).

    Do NOT use SendMessageW/WM_NCLBUTTONDOWN here — that enters a modal Win32 loop
    which crashes Tkinter when combined with remove_borders().
    """
    drag = {"active": False, "off_x": 0, "off_y": 0, "hwnd": None}

    def _start(e):
        if e.widget.winfo_class() == "Button":
            return
        if can_start and not can_start(e):
            return
        drag["active"] = True
        drag["off_x"] = e.x_root - win.winfo_x()
        drag["off_y"] = e.y_root - win.winfo_y()
        drag["hwnd"] = _hwnd(win)
        if logger:
            logger.info(
                "drag start at +%s+%s", win.winfo_x(), win.winfo_y()
            )
        if on_start:
            on_start(e)
        win.bind("<B1-Motion>", _motion, add="+")
        win.bind("<ButtonRelease-1>", _end, add="+")

    def _motion(e):
        if not drag["active"]:
            return
        requested_x = e.x_root - drag["off_x"]
        requested_y = e.y_root - drag["off_y"]
        if drag["hwnd"] and user32 is not None:
            # Apply the move directly instead of queuing another Tk geometry
            # request. Keep size, z-order, and activation unchanged.
            user32.SetWindowPos(
                drag["hwnd"],
                0,
                int(requested_x),
                int(requested_y),
                0,
                0,
                0x0015,  # SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
            )
        else:
            win.geometry(f"+{requested_x}+{requested_y}")

    def _end(_e=None):
        if not drag["active"]:
            return
        drag["active"] = False
        if logger:
            try:
                logger.info(
                    "drag end at +%s+%s", win.winfo_x(), win.winfo_y()
                )
            except Exception:
                pass
        try:
            win.unbind("<B1-Motion>")
            win.unbind("<ButtonRelease-1>")
        except Exception:
            pass
        if on_end:
            on_end()

    def _bind(widget: tk.Widget) -> None:
        if widget.winfo_class() == "Button":
            return
        widget.bind("<Button-1>", _start)
        for child in widget.winfo_children():
            _bind(child)

    _bind(title_widget)
