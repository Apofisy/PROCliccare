"""System tray hide/restore."""

from __future__ import annotations

import os
import threading
from typing import TYPE_CHECKING, Callable

from pro_cliccare.config import get_resource_path
from pro_cliccare.deps import PIL_AVAILABLE, TRAY_AVAILABLE, Image, ImageDraw, pystray

if TYPE_CHECKING:
    import tkinter as tk


class TrayManager:
    """Hide to tray when pystray+Pillow available; otherwise fall back to taskbar."""

    def __init__(
        self,
        root: tk.Tk,
        colors: dict,
        on_exit: Callable[[], None],
        warn: Callable[[str, str], None],
        minimize_taskbar: Callable[[], None],
    ):
        self.root = root
        self.colors = colors
        self.on_exit = on_exit
        self.warn = warn
        self.minimize_taskbar = minimize_taskbar
        self.tray_icon = None

    def toggle(self) -> None:
        if self.root.winfo_viewable():
            self.hide()
        else:
            self.restore()

    def hide(self) -> None:
        if not TRAY_AVAILABLE or not PIL_AVAILABLE or pystray is None or Image is None:
            self.warn(
                "TRAY UNAVAILABLE",
                "System tray requires 'pystray' and 'Pillow'.\n"
                "Minimizing to the taskbar instead.\n"
                "Run: pip install pystray Pillow",
            )
            self.minimize_taskbar()
            return

        self.root.withdraw()

        def _create_image():
            for path in (
                get_resource_path("favicon.png"),
                get_resource_path("favicon.ico"),
            ):
                if os.path.exists(path):
                    try:
                        return Image.open(path).resize((64, 64))
                    except Exception:
                        pass
            img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
            draw = ImageDraw.Draw(img)
            draw.rounded_rectangle(
                (4, 4, 60, 60),
                radius=10,
                outline=self.colors["cyan_neon"],
                width=6,
            )
            draw.rounded_rectangle(
                (20, 20, 44, 44),
                radius=5,
                fill=self.colors["cyan_neon"],
            )
            return img

        def _on_tray(icon, item):
            label = str(item)
            if label == "Restore":
                icon.stop()
                self.root.after(0, self.restore)
            elif label == "Exit":
                icon.stop()
                self.root.after(0, self.on_exit)

        menu = pystray.Menu(
            pystray.MenuItem("Restore", _on_tray, default=True),
            pystray.MenuItem("Exit", _on_tray),
        )
        self.tray_icon = pystray.Icon(
            "Pro Cliccare", _create_image(), "Pro Cliccare", menu
        )
        threading.Thread(target=self.tray_icon.run, daemon=True).start()

    def restore(self) -> None:
        self.root.deiconify()
        if self.tray_icon:
            try:
                self.tray_icon.stop()
            except Exception:
                pass
            self.tray_icon = None

    def stop(self) -> None:
        if self.tray_icon:
            try:
                self.tray_icon.stop()
            except Exception:
                pass
            self.tray_icon = None
