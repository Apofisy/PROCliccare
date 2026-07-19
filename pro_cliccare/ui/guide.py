"""Singleton quick-start guide window."""

from __future__ import annotations

import tkinter as tk

from pro_cliccare.config import APP_NAME, get_resource_path
from pro_cliccare.win32 import window as win32_window


def show_guide(
    root: tk.Tk,
    colors: dict,
    existing: tk.Toplevel | None,
    apply_transparency,
) -> tk.Toplevel:
    """Open the quick-start guide, or focus *existing* if still alive."""
    if existing is not None and existing.winfo_exists():
        existing.lift()
        existing.focus_force()
        return existing

    win = tk.Toplevel(root)
    win.overrideredirect(True)
    win.geometry(f"380x580+{root.winfo_x() + 25}+{root.winfo_y() + 25}")
    win.configure(bg=colors["bg_deep"])
    win.attributes("-topmost", True)
    apply_transparency()

    win32_window.set_icon(win, get_resource_path)

    title = tk.Frame(win, bg=colors["bg_deep"], height=30)
    title.pack(fill="x")
    tk.Label(
        title,
        text="PRO CLICCARE GUIDE",
        fg=colors["cyan_neon"],
        bg=colors["bg_deep"],
        font=("Consolas", 8, "bold"),
    ).pack(side="left", padx=10)
    tk.Button(
        title,
        text="✕",
        command=win.destroy,
        bg=colors["bg_deep"],
        fg=colors["danger_neon"],
        bd=0,
        activebackground=colors["danger_neon"],
        activeforeground=colors["bg_deep"],
        font=("Segoe UI", 10, "bold"),
    ).pack(side="right", padx=5)

    win32_window.bind_window_drag(title, win)

    glass = tk.Frame(
        win,
        bg=colors["bg_glass"],
        highlightbackground=colors["border_neon"],
        highlightthickness=1,
    )
    glass.pack(fill="both", expand=True, padx=10, pady=10)

    txt = tk.Text(
        glass,
        bg=colors["bg_glass"],
        fg=colors["text_main"],
        font=("Segoe UI", 9),
        bd=0,
        highlightthickness=0,
        wrap="word",
    )
    txt.pack(fill="both", expand=True, padx=10, pady=10)
    txt.insert(
        "1.0",
        (
            f"{APP_NAME} — QUICK START GUIDE\n"
            "─────────────────────────────────────\n\n"
            "1. CONFIGURE YOUR ENGINE  (ENGINE TAB)\n"
            "   • Set Min/Max delays to simulate human clicking.\n"
            "   • Min Delay must be ≤ Max Delay.\n"
            "   • Rounds: use 0 for infinite loops.\n"
            "   • Use 'Jitter PX' to avoid the exact same pixel.\n"
            "   • Enable 'Smooth Move' for gradual cursor travel.\n"
            "   • Enable 'Auto Screenshots' to document steps.\n"
            "   • Pick one or more screenshot monitors (or All displays).\n"
            "   • Settings auto-save when you leave a field.\n\n"
            "2. CAPTURE YOUR PINS  (PINS TAB)\n"
            "   • Enter the number of points to record.\n"
            "   • Click 'RECORD' and click the spots on screen.\n"
            "   • Customise each pin (Right Click, Double Click…).\n"
            "   • EXPORT / IMPORT pin profiles as JSON.\n"
            "   • Press ESC to cancel and restore previous pins.\n\n"
            "3. EXECUTE & STEALTH  (RUNNING)\n"
            "   • Click 'START' or use CTRL+ALT+S.\n"
            "   • Use CTRL+ALT+Q to stop instantly.\n"
            "   • SYS → 'HIDE FROM CAPTURE' hides the app from\n"
            "     screen-capture tools (off by default).\n"
            "   • Click ▲/▼ to shrink the window while running.\n\n"
            "4. VIEW YOUR TRACES  (LOG BUTTON)\n"
            "   • Click 'LOG' to open the Pro Explorer.\n"
            "   • Select a session to see its screenshots.\n"
            "   • Hover for a large preview; click to open full size.\n"
            "   • Open 'Step_Report.html' from the Explorer.\n\n"
            "▶ SYSTEM HOTKEYS\n"
            "   START           : CTRL + ALT + S\n"
            "   STOP            : CTRL + ALT + Q\n"
            "   HIDE TO TRAY    : CTRL + ALT + T\n"
            "   EMERGENCY EXIT  : CTRL + ALT + E\n\n"
            "   To rebind: open SYS, click a hotkey row, then press modifiers\n"
            "   and/or a letter, digit, or F1–F12. Each key shows live on the\n"
            "   button. Press ESC to cancel. Other actions are blocked until done.\n\n"
            "   Supported: any mix of CTRL / ALT / SHIFT / WIN plus one key\n"
            "   (A–Z, 0–9, F1–F12), or a single F-key alone. Windows does not\n"
            "   support multi-key chords (e.g. A then B) as one global hotkey.\n\n"
            "Created by Apofisy with Cursor\n"
        ),
    )
    txt.configure(state="disabled")
    return win
