"""Engine, Pins, and Sys panel builders."""

from __future__ import annotations

import tkinter as tk
from typing import Callable

from pro_cliccare.ui.scrollable import make_scrollable
from pro_cliccare.ui.widgets import NeonToggle, ProButton
from pro_cliccare.win32.hotkeys import HOTKEY_ACTIONS

# Character width for toggle/setting labels (must fit "HIDE FROM CAPTURE", etc.)
_TOGGLE_LABEL_WIDTH = 18
_ENTRY_LABEL_WIDTH = 12


def _bind_entry_autosave(entry: tk.Entry, on_save: Callable[[], None]) -> None:
    """Save the config when the entry loses focus or Enter is pressed."""
    entry.bind("<FocusOut>", lambda _e: on_save())
    entry.bind("<Return>", lambda _e: on_save())


def build_engine_panel(app) -> None:
    """ENGINE tab: delays, rounds, jitter, order/move/screenshot toggles,
    and the screenshot-monitor checklist."""
    colors = app.colors
    f = make_scrollable(app.panel_f, colors)

    def _entry_row(lbl: str, var: tk.StringVar) -> tk.Entry:
        r = tk.Frame(f, bg=colors["bg_glass"])
        r.pack(fill="x", pady=4)
        tk.Label(
            r,
            text=lbl,
            fg=colors["text_muted"],
            bg=colors["bg_glass"],
            font=("Segoe UI", 8, "bold"),
            width=_ENTRY_LABEL_WIDTH,
            anchor="w",
        ).pack(side="left")
        entry = tk.Entry(
            r,
            textvariable=var,
            bg=colors["bg_deep"],
            fg=colors["cyan_neon"],
            insertbackground=colors["cyan_neon"],
            selectbackground=colors["cyan_neon"],
            selectforeground=colors["bg_deep"],
            highlightbackground=colors["border_neon"],
            highlightcolor=colors["cyan_neon"],
            highlightthickness=1,
            bd=0,
            relief="flat",
            width=10,
        )
        entry.pack(side="left")
        _bind_entry_autosave(entry, app.save_config_from_ui)
        return entry

    def _toggle_row(lbl: str, var: tk.BooleanVar, cmd=None):
        r = tk.Frame(f, bg=colors["bg_glass"])
        r.pack(fill="x", pady=4)
        tk.Label(
            r,
            text=lbl,
            fg=colors["text_muted"],
            bg=colors["bg_glass"],
            font=("Segoe UI", 8, "bold"),
            width=_TOGGLE_LABEL_WIDTH,
            anchor="w",
        ).pack(side="left")
        NeonToggle(
            r, var, command=cmd or app.save_config_from_ui, colors=colors
        ).pack(side="right", padx=5)

    _entry_row("MIN DELAY", app.min_var)
    _entry_row("MAX DELAY", app.max_var)
    _entry_row("ROUNDS", app.rounds_var)

    jr = tk.Frame(f, bg=colors["bg_glass"])
    jr.pack(fill="x", pady=4)
    tk.Label(
        jr,
        text="JITTER PX",
        fg=colors["text_muted"],
        bg=colors["bg_glass"],
        font=("Segoe UI", 8, "bold"),
        width=_ENTRY_LABEL_WIDTH,
        anchor="w",
    ).pack(side="left")
    jitter_entry = tk.Entry(
        jr,
        textvariable=app.jitter_px_var,
        bg=colors["bg_deep"],
        fg=colors["cyan_neon"],
        insertbackground=colors["cyan_neon"],
        selectbackground=colors["cyan_neon"],
        selectforeground=colors["bg_deep"],
        highlightbackground=colors["border_neon"],
        highlightcolor=colors["cyan_neon"],
        highlightthickness=1,
        bd=0,
        relief="flat",
        width=5,
    )
    jitter_entry.pack(side="left")
    _bind_entry_autosave(jitter_entry, app.save_config_from_ui)
    NeonToggle(
        jr, app.jitter_en_var, command=app.save_config_from_ui, colors=colors
    ).pack(side="right", padx=5)

    _toggle_row("RANDOM ORD", app.random_order_var)
    _toggle_row("SMOOTH MOVE", app.smooth_move_var)
    _toggle_row("AUTO SCREENSHOTS", app.screenshot_var)

    tk.Label(
        f,
        text="SCREENSHOT MONITORS",
        fg=colors["cyan_neon"],
        bg=colors["bg_glass"],
        font=("Consolas", 7, "bold"),
    ).pack(anchor="w", pady=(6, 2))

    # Scrollable checklist so all displays stay reachable in the short panel
    mon_outer = tk.Frame(
        f,
        bg=colors["bg_deep"],
        highlightbackground=colors["border_neon"],
        highlightthickness=1,
    )
    mon_outer.pack(fill="x", pady=(0, 4))

    list_h = app.sx(72)
    mon_canvas = tk.Canvas(
        mon_outer,
        bg=colors["bg_deep"],
        highlightthickness=0,
        height=list_h,
    )
    mon_scroll = tk.Scrollbar(
        mon_outer,
        orient="vertical",
        command=mon_canvas.yview,
        bg=colors["bg_glass"],
        troughcolor=colors["bg_deep"],
        activebackground=colors["cyan_neon"],
        width=10,
    )
    mon_box = tk.Frame(mon_canvas, bg=colors["bg_deep"])
    mon_box.bind(
        "<Configure>",
        lambda _e: mon_canvas.configure(scrollregion=mon_canvas.bbox("all")),
    )
    mon_win = mon_canvas.create_window((0, 0), window=mon_box, anchor="nw")

    def _mon_canvas_width(e):
        mon_canvas.itemconfigure(mon_win, width=e.width)

    mon_canvas.bind("<Configure>", _mon_canvas_width)
    mon_canvas.configure(yscrollcommand=mon_scroll.set)
    mon_canvas.pack(side="left", fill="both", expand=True)
    mon_scroll.pack(side="right", fill="y")

    def _mon_wheel(e):
        mon_canvas.yview_scroll(int(-1 * (e.delta / 120)), "units")

    mon_canvas.bind("<MouseWheel>", _mon_wheel)
    mon_box.bind("<MouseWheel>", _mon_wheel)

    app.ensure_monitor_vars(refresh=True)
    for mon in app.available_monitors:
        idx = mon["index"]
        var = app.monitor_vars[idx]
        cb = tk.Checkbutton(
            mon_box,
            text=mon["label"],
            variable=var,
            command=lambda i=idx: app.on_monitor_toggle(i),
            bg=colors["bg_deep"],
            fg=colors["text_main"],
            activebackground=colors["bg_deep"],
            activeforeground=colors["cyan_neon"],
            selectcolor=colors["bg_glass"],
            highlightthickness=0,
            bd=0,
            font=("Segoe UI", 7),
            anchor="w",
        )
        cb.pack(fill="x", padx=4, pady=1)
        cb.bind("<MouseWheel>", _mon_wheel)

    from pro_cliccare.automation.screenshots import monitors_need_mss_note

    if monitors_need_mss_note(app.available_monitors):
        tk.Label(
            f,
            text="Per-monitor capture needs: pip install mss",
            fg=colors["text_muted"],
            bg=colors["bg_glass"],
            font=("Segoe UI", 6),
            anchor="w",
        ).pack(fill="x", pady=(0, 2))
    elif len(app.available_monitors) > 1:
        tk.Label(
            f,
            text=f"{len(app.available_monitors) - 1} monitor(s) + all displays",
            fg=colors["text_muted"],
            bg=colors["bg_glass"],
            font=("Segoe UI", 6),
            anchor="w",
        ).pack(fill="x", pady=(0, 2))


def build_pins_panel(app) -> None:
    """PINS tab: record/clear/export/import controls and the pin list
    (per-pin button and click-count editors)."""
    colors = app.colors
    f = make_scrollable(app.panel_f, colors)

    btns = tk.Frame(f, bg=colors["bg_glass"])
    btns.pack(fill="x")
    count_entry = tk.Entry(
        btns,
        textvariable=app.record_count_var,
        bg=colors["bg_deep"],
        fg=colors["cyan_neon"],
        insertbackground=colors["cyan_neon"],
        selectbackground=colors["cyan_neon"],
        selectforeground=colors["bg_deep"],
        highlightbackground=colors["border_neon"],
        highlightcolor=colors["cyan_neon"],
        highlightthickness=1,
        bd=0,
        relief="flat",
        width=3,
    )
    count_entry.pack(side="left", padx=2)
    ProButton(
        btns,
        "RECORD",
        app.start_recording,
        color=colors["orange_neon"],
        colors=colors,
        width=app.sx(70),
        height=app.sx(30),
    ).pack(side="left", padx=2)
    ProButton(
        btns,
        "CLEAR",
        app.clear_pins,
        color=colors["danger_neon"],
        colors=colors,
        width=app.sx(60),
        height=app.sx(30),
    ).pack(side="left", padx=2)

    io_row = tk.Frame(f, bg=colors["bg_glass"])
    io_row.pack(fill="x", pady=(4, 0))
    ProButton(
        io_row,
        "EXPORT",
        app.export_pins,
        color=colors["cyan_neon"],
        colors=colors,
        width=app.sx(100),
        height=app.sx(30),
    ).pack(side="left", expand=True, padx=2)
    ProButton(
        io_row,
        "IMPORT",
        app.import_pins,
        color=colors["cyan_neon"],
        colors=colors,
        width=app.sx(100),
        height=app.sx(30),
    ).pack(side="left", expand=True, padx=2)

    inner = tk.Frame(
        f,
        bg=colors["bg_deep"],
        highlightbackground=colors["border_neon"],
        highlightthickness=1,
    )
    inner.pack(fill="x", pady=5)

    for i, p in enumerate(app.pins):
        r = tk.Frame(inner, bg=colors["bg_deep"])
        r.pack(fill="x", pady=2)
        tk.Label(
            r,
            text=f"#{i + 1} {p['x']},{p['y']}",
            fg=colors["text_main"],
            bg=colors["bg_deep"],
            font=("Consolas", 7),
            width=10,
            anchor="w",
        ).pack(side="left", padx=5)

        bv = tk.StringVar(value=p.get("button", "left").upper())
        bo = tk.OptionMenu(
            r,
            bv,
            "LEFT",
            "RIGHT",
            command=lambda _a, idx=i, v=bv: [
                app.pins[idx].update({"button": v.get().lower()}),
                app.save_config_from_ui(),
            ],
        )
        bo.config(
            bg=colors["bg_deep"],
            fg=colors["cyan_neon"],
            font=("Segoe UI", 6, "bold"),
            bd=0,
            highlightthickness=0,
            width=5,
        )
        bo["menu"].config(
            bg=colors["bg_glass"],
            fg=colors["cyan_neon"],
            font=("Segoe UI", 7),
        )
        bo.pack(side="left")

        cv = tk.StringVar(value=str(p.get("clicks", 0)))
        co = tk.OptionMenu(
            r,
            cv,
            "0",
            "1",
            "2",
            command=lambda _a, idx=i, v=cv: [
                app.pins[idx].update({"clicks": int(v.get())}),
                app.save_config_from_ui(),
            ],
        )
        co.config(
            bg=colors["bg_deep"],
            fg=colors["orange_neon"],
            font=("Segoe UI", 6, "bold"),
            bd=0,
            highlightthickness=0,
            width=2,
        )
        co["menu"].config(
            bg=colors["bg_glass"],
            fg=colors["orange_neon"],
            font=("Segoe UI", 7),
        )
        co.pack(side="left", padx=2)

        tk.Button(
            r,
            text="✕",
            command=lambda idx=i: app.remove_pin(idx),
            bg=colors["bg_deep"],
            fg=colors["danger_neon"],
            bd=0,
            activebackground=colors["danger_neon"],
            activeforeground=colors["bg_deep"],
        ).pack(side="right", padx=5)


def build_sys_panel(app) -> None:
    """SYS (EXTRA) panel: window toggles, theme, transparency, hotkey rows."""
    colors = app.colors
    f = make_scrollable(app.panel_f, colors)

    def _toggle_row(lbl: str, var: tk.BooleanVar, cmd=None):
        r = tk.Frame(f, bg=colors["bg_glass"])
        r.pack(fill="x", pady=4)
        tk.Label(
            r,
            text=lbl,
            fg=colors["text_muted"],
            bg=colors["bg_glass"],
            font=("Segoe UI", 8, "bold"),
            width=_TOGGLE_LABEL_WIDTH,
            anchor="w",
        ).pack(side="left")
        NeonToggle(r, var, command=cmd or app.update_sys, colors=colors).pack(
            side="right", padx=5
        )

    _toggle_row("ALWAYS TOP", app.always_top_var)
    _toggle_row("HIDE FROM CAPTURE", app.affinity_var, app.apply_affinity_setting)

    r = tk.Frame(f, bg=colors["bg_glass"])
    r.pack(fill="x", pady=4)
    tk.Label(
        r,
        text="LIGHT THEME",
        fg=colors["text_muted"],
        bg=colors["bg_glass"],
        font=("Segoe UI", 8, "bold"),
        width=_TOGGLE_LABEL_WIDTH,
        anchor="w",
    ).pack(side="left")
    NeonToggle(r, app.theme_bool_var, command=app.change_theme, colors=colors).pack(
        side="right", padx=5
    )

    tk.Label(
        f,
        text="SYSTEM HOTKEYS",
        fg=colors["cyan_neon"],
        bg=colors["bg_glass"],
        font=("Consolas", 8, "bold"),
    ).pack(pady=(5, 5))

    tr = tk.Frame(f, bg=colors["bg_glass"])
    tr.pack(fill="x", pady=4)
    tk.Label(
        tr,
        text="TRANSPARENCY",
        fg=colors["text_muted"],
        bg=colors["bg_glass"],
        font=("Segoe UI", 8, "bold"),
        width=_TOGGLE_LABEL_WIDTH,
        anchor="w",
    ).pack(side="left")
    tk.Scale(
        tr,
        from_=1,
        to=10,
        orient="horizontal",
        variable=app.transparency_var,
        command=lambda _e: [app.apply_transparency(), app.save_config_from_ui()],
        bg=colors["bg_glass"],
        fg=colors["cyan_neon"],
        highlightthickness=0,
        bd=0,
        troughcolor=colors["bg_deep"],
        activebackground=colors["cyan_neon"],
        showvalue=False,
        length=80,
    ).pack(side="right", padx=5)

    app.hk_btns: dict[str, tk.Button] = {}
    for act in HOTKEY_ACTIONS:
        hr = tk.Frame(f, bg=colors["bg_glass"])
        hr.pack(fill="x", pady=2)
        tk.Label(
            hr,
            text=act.upper(),
            fg=colors["text_muted"],
            bg=colors["bg_glass"],
            font=("Segoe UI", 7, "bold"),
            width=8,
            anchor="w",
        ).pack(side="left")
        b = tk.Button(
            hr,
            text=app.get_hk_text(act),
            command=lambda a=act: app.start_hk_listen(a),
            bg=colors["bg_deep"],
            fg=colors["cyan_neon"],
            font=("Consolas", 7),
            bd=1,
            relief="flat",
            highlightbackground=colors["border_neon"],
            highlightthickness=1,
        )
        b.pack(side="right", fill="x", expand=True, padx=5)
        app.hk_btns[act] = b
