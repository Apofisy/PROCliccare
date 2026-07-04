"""On-screen pin recording overlay."""

from __future__ import annotations

import sys
import tkinter as tk
from typing import Callable

from pro_cliccare.win32.mouse import get_cursor_pos, get_virtual_screen_geometry


def start_recording(
    root: tk.Tk,
    colors: dict,
    total: int,
    current_pins: list[dict],
    on_done: Callable[[list[dict]], None],
    on_cancel: Callable[[list[dict]], None],
    show_feedback: Callable[[int, int], None],
) -> None:
    """Fullscreen overlay to capture click positions. ESC restores old pins."""
    old_pins = list(current_pins)
    pins: list[dict] = []

    root.withdraw()
    vx, vy, vw, vh = get_virtual_screen_geometry()
    overlay = tk.Toplevel()
    overlay.overrideredirect(True)
    overlay.geometry(f"{vw}x{vh}+{vx}+{vy}")
    overlay.attributes("-alpha", 0.3, "-topmost", True)
    overlay.configure(bg="black")
    lbl = tk.Label(
        overlay,
        text=f"RECORDING PINS: 1/{total}",
        fg=colors["cyan_neon"],
        bg="black",
        font=("Consolas", 20, "bold"),
    )
    lbl.place(x=vw // 2, y=vh // 2, anchor="center")

    def _finish():
        overlay.destroy()
        root.deiconify()
        on_done(pins)

    def _cancel(_e=None):
        overlay.destroy()
        root.deiconify()
        on_cancel(old_pins)

    def _click(e):
        if sys.platform == "win32":
            x, y = get_cursor_pos()
            pins.append({"x": x, "y": y, "button": "left", "clicks": 0})
        else:
            pins.append(
                {"x": e.x_root, "y": e.y_root, "button": "left", "clicks": 0}
            )

        show_feedback(e.x_root, e.y_root)
        if len(pins) >= total:
            _finish()
        else:
            lbl.configure(text=f"RECORDING PINS: {len(pins) + 1}/{total}")

    overlay.bind("<Button-1>", _click)
    overlay.bind("<Escape>", _cancel)
    overlay.focus_force()
