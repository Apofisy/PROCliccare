"""Scrollable panel container for tab content."""

from __future__ import annotations

import tkinter as tk


def make_scrollable(parent: tk.Widget, colors: dict) -> tk.Frame:
    """Create a scrollable region inside *parent* and return the inner content frame.

    Scrollbar and mouse-wheel scrolling are enabled only when content exceeds
    the visible area.
    """
    outer = tk.Frame(parent, bg=colors["bg_glass"])
    outer.pack(fill="both", expand=True)

    canvas = tk.Canvas(
        outer,
        bg=colors["bg_glass"],
        highlightthickness=0,
        bd=0,
    )
    scrollbar = tk.Scrollbar(
        outer,
        orient="vertical",
        command=canvas.yview,
        bg=colors["bg_glass"],
        troughcolor=colors["bg_deep"],
        activebackground=colors["cyan_neon"],
        width=10,
    )
    inner = tk.Frame(canvas, bg=colors["bg_glass"])
    state = {"needed": False, "wheel_bound": False}

    def _content_height() -> int:
        bbox = canvas.bbox("all")
        if not bbox:
            return 0
        return int(bbox[3] - bbox[1])

    def _view_height() -> int:
        h = canvas.winfo_height()
        return max(h, 1)

    def _update_scroll_state(_event=None) -> None:
        canvas.update_idletasks()
        needed = _content_height() > _view_height() + 2
        if needed == state["needed"]:
            return
        state["needed"] = needed
        if needed:
            if not scrollbar.winfo_ismapped():
                scrollbar.pack(side="right", fill="y")
        else:
            canvas.yview_moveto(0)
            if scrollbar.winfo_ismapped():
                scrollbar.pack_forget()

    def _on_inner_configure(_event=None) -> None:
        canvas.configure(scrollregion=canvas.bbox("all"))
        outer.after_idle(_update_scroll_state)

    def _on_canvas_configure(event) -> None:
        canvas.itemconfigure(win_id, width=event.width)
        outer.after_idle(_update_scroll_state)

    inner.bind("<Configure>", _on_inner_configure)
    win_id = canvas.create_window((0, 0), window=inner, anchor="nw")
    canvas.bind("<Configure>", _on_canvas_configure)
    canvas.configure(yscrollcommand=scrollbar.set)

    canvas.pack(side="left", fill="both", expand=True)

    def _wheel(event) -> None:
        if not state["needed"]:
            return "break"
        canvas.yview_scroll(int(-1 * (event.delta / 120)), "units")
        return "break"

    for w in (canvas, inner, outer):
        w.bind("<MouseWheel>", _wheel, add="+")

    def _bind_wheel_tree(widget: tk.Widget) -> None:
        if state["wheel_bound"]:
            return
        state["wheel_bound"] = True

        def _walk(w: tk.Widget) -> None:
            w.bind("<MouseWheel>", _wheel, add="+")
            for child in w.winfo_children():
                _walk(child)

        _walk(widget)

    inner.bind("<Map>", lambda _e: _bind_wheel_tree(inner), add="+")
    outer.after_idle(_update_scroll_state)

    return inner
