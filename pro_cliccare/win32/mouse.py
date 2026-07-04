"""Mouse input and virtual-screen geometry."""

from __future__ import annotations

import ctypes
import sys
import time
from ctypes import wintypes

GWL_STYLE = -16
WM_HOTKEY = 0x0312
WM_QUIT = 0x0012
WM_APP_REHOOK = 0x8001
WM_APP_SUSPEND = 0x8002
WDA_NONE = 0x00000000
WDA_EXCLUDEFROMCAPTURE = 0x00000011

if sys.platform == "win32":
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    # Prefer pro_cliccare.win32.dpi.init_dpi_awareness() from main.py first.
    # Fallback here if mouse is imported without going through main.
    try:
        from pro_cliccare.win32.dpi import init_dpi_awareness

        init_dpi_awareness()
    except Exception:
        try:
            ctypes.windll.shcore.SetProcessDpiAwareness(2)
        except Exception:
            try:
                ctypes.windll.user32.SetProcessDPIAware()
            except Exception:
                pass
else:
    user32 = None
    kernel32 = None


class Point(ctypes.Structure):
    _fields_ = [("x", wintypes.LONG), ("y", wintypes.LONG)]


class Msg(ctypes.Structure):
    _fields_ = [
        ("hwnd", wintypes.HWND),
        ("message", wintypes.UINT),
        ("wParam", wintypes.WPARAM),
        ("lParam", wintypes.LPARAM),
        ("time", wintypes.DWORD),
        ("pt", Point),
    ]


class MouseInput(ctypes.Structure):
    _fields_ = [
        ("dx", wintypes.LONG),
        ("dy", wintypes.LONG),
        ("mouseData", wintypes.DWORD),
        ("dwFlags", wintypes.DWORD),
        ("time", wintypes.DWORD),
        ("dwExtraInfo", wintypes.WPARAM),
    ]


class InputUnion(ctypes.Union):
    _fields_ = [("mi", MouseInput)]


class Input(ctypes.Structure):
    _fields_ = [("type", wintypes.DWORD), ("union", InputUnion)]


def get_virtual_screen_geometry() -> tuple[int, int, int, int]:
    """Return (left, top, width, height) of the full virtual desktop."""
    if sys.platform != "win32" or user32 is None:
        return 0, 0, 1920, 1080
    return (
        user32.GetSystemMetrics(76),
        user32.GetSystemMetrics(77),
        user32.GetSystemMetrics(78),
        user32.GetSystemMetrics(79),
    )


def get_cursor_pos() -> tuple[int, int]:
    """Return the cursor position in physical (per-monitor DPI) pixels."""
    if sys.platform != "win32" or user32 is None:
        return 0, 0
    try:
        prev_ctx = user32.SetThreadDpiAwarenessContext(ctypes.c_void_p(-4))
    except AttributeError:
        prev_ctx = None
    pt = Point()
    user32.GetCursorPos(ctypes.byref(pt))
    if prev_ctx:
        user32.SetThreadDpiAwarenessContext(prev_ctx)
    return pt.x, pt.y


def _set_cursor_pos(x: int, y: int) -> None:
    """Move the cursor to physical pixel (x, y), DPI-awareness pinned."""
    if sys.platform != "win32" or user32 is None:
        return
    try:
        prev_ctx = user32.SetThreadDpiAwarenessContext(ctypes.c_void_p(-4))
    except AttributeError:
        prev_ctx = None
    user32.SetCursorPos(int(x), int(y))
    if prev_ctx:
        user32.SetThreadDpiAwarenessContext(prev_ctx)


def move_mouse_smooth(
    x: int, y: int, duration: float = 0.25, steps: int = 20
) -> None:
    """Linearly interpolate the cursor from its current position to (x, y)."""
    if sys.platform != "win32" or user32 is None:
        return
    steps = max(1, int(steps))
    duration = max(0.0, float(duration))
    x0, y0 = get_cursor_pos()
    tx, ty = int(x), int(y)
    if steps == 1 or duration <= 0:
        _set_cursor_pos(tx, ty)
        return
    delay = duration / steps
    for i in range(1, steps + 1):
        t = i / steps
        _set_cursor_pos(int(x0 + (tx - x0) * t), int(y0 + (ty - y0) * t))
        time.sleep(delay)


def send_mouse_click(
    x: int,
    y: int,
    button: str = "left",
    clicks: int = 0,
    smooth: bool = False,
) -> None:
    """Move to (x, y) and click *clicks* times with the given button.

    clicks == 0 means move-only (no button events are sent).
    """
    if sys.platform != "win32" or user32 is None:
        return
    if smooth:
        move_mouse_smooth(x, y)
    else:
        _set_cursor_pos(x, y)
    time.sleep(0.05)
    if clicks == 0:
        return
    down_flag, up_flag = (
        (0x0002, 0x0004) if button.lower() == "left" else (0x0008, 0x0010)
    )
    for _ in range(clicks):
        user32.SendInput(
            1,
            ctypes.byref(
                Input(type=0, union=InputUnion(mi=MouseInput(0, 0, 0, down_flag, 0, 0)))
            ),
            ctypes.sizeof(Input),
        )
        time.sleep(0.03)
        user32.SendInput(
            1,
            ctypes.byref(
                Input(type=0, union=InputUnion(mi=MouseInput(0, 0, 0, up_flag, 0, 0)))
            ),
            ctypes.sizeof(Input),
        )
        if clicks > 1:
            time.sleep(0.08)
