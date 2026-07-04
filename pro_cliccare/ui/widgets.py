"""Custom neon UI widgets."""

from __future__ import annotations

import tkinter as tk


class ProButton(tk.Canvas):
    """Neon-bordered canvas button with glow and press feedback."""

    def __init__(
        self,
        parent,
        text: str = "",
        command=None,
        color: str = "#00f2ff",
        colors: dict | None = None,
        width: int = 80,
        height: int = 30,
    ):
        super().__init__(
            parent, width=width, height=height, bg=parent["bg"], highlightthickness=0, bd=0
        )
        self.text = text
        self.command = command or (lambda: None)
        self.color = color
        self.colors = colors or {}
        self.width = width
        self.height = height
        self.is_hovered = False
        self.state = "normal"
        self.bind("<ButtonPress-1>", self._on_press)
        self.bind("<ButtonRelease-1>", self._on_release)
        self.bind("<Enter>", self._on_enter)
        self.bind("<Leave>", self._on_leave)
        self._draw()

    def configure(self, **kwargs):
        """Handle state/text/color ourselves; pass the rest to Canvas."""
        if "state" in kwargs:
            self.state = kwargs.pop("state")
            self._draw()
        if "text" in kwargs:
            self.text = kwargs.pop("text")
            self._draw()
        if "color" in kwargs:
            self.color = kwargs.pop("color")
            self._draw()
        return super().configure(**kwargs)

    def _draw(self, glow: bool = False, active: bool = False):
        """Redraw the button: rounded body, optional glow rings, label."""
        self.delete("all")
        radius = 5
        x1, y1, x2, y2 = 2, 2, self.width - 2, self.height - 2
        is_disabled = self.state == "disabled"

        if is_disabled:
            bg_c = self.colors["bg_glass"]
            text_c = self.colors["text_muted"]
            border_c = self.colors["text_muted"]
        else:
            bg_c = self.color if active else self.colors["bg_glass"]
            text_c = self.colors["bg_deep"] if active else self.color
            border_c = self.color

        if self.is_hovered and not active and not is_disabled:
            self._rounded_rect(
                x1, y1, x2, y2, radius, fill=self.colors["bg_deep"], outline="", width=0
            )

        if active and not is_disabled:
            x1 += 1
            y1 += 1
            x2 += 1
            y2 += 1

        if glow and not active and not is_disabled:
            for i in range(3):
                self._rounded_rect(
                    x1 - i, y1 - i, x2 + i, y2 + i, radius + i, outline=self.color, width=1
                )

        self._rounded_rect(x1, y1, x2, y2, radius, fill=bg_c, outline=border_c, width=2)

        cx = self.width // 2 + (1 if active else 0)
        cy = self.height // 2 + (1 if active else 0)
        self.create_text(
            cx,
            cy,
            text=self.text,
            fill=text_c,
            font=("Segoe UI", 9, "bold"),
        )

    def _on_enter(self, _e):
        self.is_hovered = True
        self._draw(glow=True)

    def _on_leave(self, _e):
        self.is_hovered = False
        self._draw()

    def _on_press(self, _e):
        if self.state == "disabled":
            return
        self._draw(glow=self.is_hovered, active=True)
        self.update_idletasks()

    def _on_release(self, e):
        if self.state == "disabled":
            return

        def _finish():
            self._draw(glow=self.is_hovered, active=False)
            if 0 <= e.x <= self.width and 0 <= e.y <= self.height:
                self.command()

        self.after(100, _finish)

    def _rounded_rect(self, x1, y1, x2, y2, r, **kw):
        pts = [
            x1 + r, y1, x1 + r, y1, x2 - r, y1, x2 - r, y1,
            x2, y1, x2, y1 + r, x2, y1 + r, x2, y2 - r,
            x2, y2 - r, x2, y2, x2 - r, y2, x2 - r, y2,
            x1 + r, y2, x1 + r, y2, x1, y2, x1, y2 - r,
            x1, y2 - r, x1, y1 + r, x1, y1 + r, x1, y1,
        ]
        return self.create_polygon(pts, smooth=True, **kw)


class NeonToggle(tk.Canvas):
    """Animated neon toggle switch."""

    def __init__(
        self,
        parent,
        variable: tk.BooleanVar,
        command=None,
        colors: dict = None,
        scale: float = 1.0,
    ):
        self.scale = scale
        self.colors = colors or {}
        w, h = int(36 * scale), int(18 * scale)
        super().__init__(parent, width=w, height=h, bg=parent["bg"], highlightthickness=0, bd=0)
        self.var = variable
        self.command = command
        self.state = self.var.get()
        self.bind("<Button-1>", self.toggle)
        self._draw()

    def toggle(self, _e=None):
        """Flip the state, sync the Tk variable, redraw, and notify."""
        self.state = not self.state
        self.var.set(self.state)
        self._draw()
        if self.command:
            self.command()

    def _draw(self):
        self.delete("all")
        s = self.scale
        color = self.colors["cyan_neon"] if self.state else self.colors["text_muted"]
        self._rounded_rect(
            int(2 * s),
            int(2 * s),
            int(32 * s),
            int(16 * s),
            radius=int(8 * s),
            fill=self.colors["bg_deep"],
            outline=color,
            width=1,
        )
        kx = int(18 * s) if self.state else int(4 * s)
        self._rounded_rect(
            kx, int(4 * s), kx + int(12 * s), int(14 * s), radius=int(5 * s), fill=color
        )

    def _rounded_rect(self, x1, y1, x2, y2, radius, **kw):
        pts = [
            x1 + radius, y1, x1 + radius, y1, x2 - radius, y1, x2 - radius, y1,
            x2, y1, x2, y1 + radius, x2, y1 + radius, x2, y2 - radius,
            x2, y2 - radius, x2, y2, x2 - radius, y2, x2 - radius, y2,
            x1 + radius, y2, x1 + radius, y2, x1, y2, x1, y2 - radius,
            x1, y2 - radius, x1, y1 + radius, x1, y1 + radius, x1, y1,
        ]
        return self.create_polygon(pts, smooth=True, **kw)
