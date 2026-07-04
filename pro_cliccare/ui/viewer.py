"""Singleton session report explorer."""

from __future__ import annotations

import os
import sys
import tkinter as tk
from pathlib import Path
from tkinter import messagebox, ttk

from pro_cliccare.config import APP_NAME
from pro_cliccare.deps import PIL_AVAILABLE, Image, ImageTk
from pro_cliccare.ui.widgets import ProButton
from pro_cliccare.win32 import window as win32_window


def open_report_viewer(
    root: tk.Tk,
    colors: dict,
    master_session_dir: Path | None,
    existing: tk.Toplevel | None,
) -> tk.Toplevel | None:
    """Open the session report explorer, or focus *existing* if still alive.

    Returns the viewer Toplevel, or None when no master trace folder is
    configured yet.
    """
    if existing is not None and existing.winfo_exists():
        existing.lift()
        existing.focus_force()
        return existing

    if not master_session_dir or not master_session_dir.exists():
        messagebox.showwarning(
            "NOTICE",
            "No master trace folder set yet.\n"
            "Run an automation with 'Auto Screenshots' enabled first.",
        )
        return None

    viewer = tk.Toplevel(root)
    viewer.title("PRO CLICCARE Explorer")
    viewer.geometry("700x600")
    viewer.configure(bg=colors["bg_deep"])
    viewer.attributes("-topmost", True)

    if sys.platform == "win32":
        viewer.after(10, lambda: win32_window.remove_borders(viewer))

    title = tk.Frame(viewer, bg=colors["bg_deep"], height=30)
    title.pack(fill="x")
    tk.Label(
        title,
        text=f"PRO CLICCARE Explorer  {APP_NAME}",
        fg=colors["cyan_neon"],
        bg=colors["bg_deep"],
        font=("Consolas", 8, "bold"),
    ).pack(side="left", padx=10)

    def _hov(btn, c):
        btn.bind("<Enter>", lambda _e: btn.configure(bg=c))
        btn.bind("<Leave>", lambda _e: btn.configure(bg=colors["bg_deep"]))

    cb = tk.Button(
        title,
        text="✕",
        command=viewer.destroy,
        bg=colors["bg_deep"],
        fg=colors["danger_neon"],
        bd=0,
        activebackground=colors["danger_neon"],
        activeforeground=colors["bg_deep"],
        font=("Segoe UI", 10, "bold"),
    )
    cb.pack(side="right", padx=5)
    _hov(cb, colors["danger_neon"])

    mb = tk.Button(
        title,
        text="—",
        command=viewer.withdraw,
        bg=colors["bg_deep"],
        fg=colors["cyan_neon"],
        bd=0,
        activebackground=colors["cyan_neon"],
        activeforeground=colors["bg_deep"],
        font=("Segoe UI", 10, "bold"),
    )
    mb.pack(side="right", padx=5)
    _hov(mb, colors["cyan_neon"])

    win32_window.bind_window_drag(title, viewer)

    main_pane = tk.Frame(viewer, bg=colors["bg_deep"])
    main_pane.pack(fill="both", expand=True, padx=5, pady=5)

    left_pane = tk.Frame(
        main_pane,
        bg=colors["bg_glass"],
        width=200,
        highlightbackground=colors["border_neon"],
        highlightthickness=1,
    )
    left_pane.pack(side="left", fill="y", padx=(0, 5))
    left_pane.pack_propagate(False)
    tk.Label(
        left_pane,
        text="SESSIONS",
        fg=colors["orange_neon"],
        bg=colors["bg_glass"],
        font=("Consolas", 10, "bold"),
    ).pack(pady=5)
    session_lb = tk.Listbox(
        left_pane,
        bg=colors["bg_deep"],
        fg=colors["text_main"],
        selectbackground=colors["cyan_neon"],
        selectforeground=colors["bg_deep"],
        bd=0,
        highlightthickness=0,
        font=("Segoe UI", 8),
    )
    session_lb.pack(fill="both", expand=True, padx=5, pady=5)

    sessions = sorted(
        [
            d
            for d in master_session_dir.iterdir()
            if d.is_dir() and "Session_" in d.name
        ],
        key=lambda x: x.name,
        reverse=True,
    )
    for s in sessions:
        session_lb.insert(tk.END, s.name.replace("Session_", ""))

    right_pane = tk.Frame(main_pane, bg=colors["bg_deep"])
    right_pane.pack(side="right", fill="both", expand=True)

    report_btn = ProButton(
        right_pane,
        "OPEN HTML REPORT",
        lambda: None,
        color=colors["orange_neon"],
        colors=colors,
        width=200,
    )
    report_btn.pack(pady=5)

    style = ttk.Style()
    style.theme_use("clam")
    style.configure(
        "Neon.Vertical.TScrollbar",
        background=colors["bg_glass"],
        troughcolor=colors["bg_deep"],
        bordercolor=colors["border_neon"],
        arrowcolor=colors["cyan_neon"],
        lightcolor=colors["bg_glass"],
        darkcolor=colors["bg_glass"],
    )
    style.map(
        "Neon.Vertical.TScrollbar",
        background=[
            ("active", colors["cyan_neon"]),
            ("pressed", colors["cyan_neon"]),
        ],
    )

    canvas = tk.Canvas(right_pane, bg=colors["bg_deep"], highlightthickness=0)
    scrollbar = ttk.Scrollbar(
        right_pane,
        orient="vertical",
        command=canvas.yview,
        style="Neon.Vertical.TScrollbar",
    )
    scroll_frame = tk.Frame(canvas, bg=colors["bg_deep"])
    scroll_frame.bind(
        "<Configure>",
        lambda _e: canvas.configure(scrollregion=canvas.bbox("all")),
    )
    canvas.create_window((0, 0), window=scroll_frame, anchor="nw", width=480)
    canvas.configure(yscrollcommand=scrollbar.set)
    canvas.pack(side="left", fill="both", expand=True)
    scrollbar.pack(side="right", fill="y")

    def _wheel(e):
        canvas.yview_scroll(int(-1 * (e.delta / 120)), "units")

    canvas.bind("<MouseWheel>", _wheel)
    scroll_frame.bind("<MouseWheel>", _wheel)

    viewer.image_refs: list = []

    preview_win = tk.Toplevel(viewer)
    preview_win.overrideredirect(True)
    preview_win.attributes("-topmost", True)
    preview_win.withdraw()
    preview_border = tk.Frame(preview_win, bg=colors["cyan_neon"], padx=2, pady=2)
    preview_border.pack()
    preview_label = tk.Label(preview_border, bg=colors["bg_deep"])
    preview_label.pack()

    def _show_preview(e, img_path: Path):
        if not PIL_AVAILABLE or Image is None or ImageTk is None:
            return
        try:
            img = Image.open(img_path)
            img.thumbnail((600, 600))
            photo = ImageTk.PhotoImage(img)
            preview_label.configure(image=photo)
            preview_label.image = photo
            preview_win.geometry(f"+{e.x_root + 15}+{e.y_root + 15}")
            preview_win.deiconify()
        except Exception:
            pass

    def _hide_preview(_e):
        preview_win.withdraw()

    def _open_file(path: Path):
        if sys.platform == "win32":
            os.startfile(path)
        elif sys.platform == "darwin":
            os.system(f'open "{path}"')
        else:
            os.system(f'xdg-open "{path}"')

    def load_gallery(_event=None):
        sel = session_lb.curselection()
        if not sel:
            return
        session_path = sessions[sel[0]]
        for w in scroll_frame.winfo_children():
            w.destroy()
        viewer.image_refs.clear()

        imgs = sorted(session_path.glob("*.jpg"))
        if not imgs:
            tk.Label(
                scroll_frame,
                text="NO CAPTURES FOUND",
                fg=colors["text_muted"],
                bg=colors["bg_deep"],
            ).pack(pady=20)
            report_btn.configure(state="disabled")
            return

        for i, img_path in enumerate(imgs):
            step_f = tk.Frame(
                scroll_frame,
                bg=colors["bg_glass"],
                highlightbackground=colors["border_neon"],
                highlightthickness=1,
            )
            step_f.pack(fill="x", pady=6, padx=5)

            parts = img_path.name.replace(".jpg", "").split("_step_")
            time_str = parts[0] if parts else "Unknown"
            step_part = parts[1] if len(parts) > 1 else str(i + 1)
            mon_label = ""
            if "_m" in step_part:
                step_idx, mon_s = step_part.split("_m", 1)
                mon_label = (
                    " | All displays"
                    if mon_s == "0"
                    else f" | Monitor {mon_s}"
                )
            else:
                step_idx = step_part

            tk.Label(
                step_f,
                text=f"STEP #{step_idx}{mon_label} | TIME: {time_str}",
                fg=colors["cyan_neon"],
                bg=colors["bg_glass"],
                font=("Consolas", 8, "bold"),
            ).pack(anchor="w", padx=5, pady=2)

            if PIL_AVAILABLE and Image is not None and ImageTk is not None:
                try:
                    img = Image.open(img_path)
                    img.thumbnail((440, 250))
                    photo = ImageTk.PhotoImage(img)
                    viewer.image_refs.append(photo)
                    img_lbl = tk.Label(
                        step_f, image=photo, bg=colors["bg_deep"], cursor="hand2"
                    )
                    img_lbl.pack(pady=4, padx=5)
                    img_lbl.bind(
                        "<Enter>", lambda e, p=img_path: _show_preview(e, p)
                    )
                    img_lbl.bind("<Leave>", _hide_preview)
                    img_lbl.bind(
                        "<Button-1>", lambda _e, p=img_path: _open_file(p)
                    )
                except Exception:
                    tk.Label(
                        step_f,
                        text="[ IMAGE CORRUPT ]",
                        fg=colors["danger_neon"],
                        bg=colors["bg_deep"],
                        height=5,
                    ).pack(fill="x", pady=5)
            else:
                tk.Label(
                    step_f,
                    text="[ Pillow not installed — cannot render image ]",
                    fg=colors["text_muted"],
                    bg=colors["bg_deep"],
                ).pack(pady=5)

        report_path = session_path / "Step_Report.html"
        if report_path.exists():
            report_btn.command = lambda p=report_path: _open_file(p)
            report_btn.configure(state="normal")
        else:
            report_btn.configure(state="disabled")

    session_lb.bind("<<ListboxSelect>>", load_gallery)
    if sessions:
        session_lb.selection_set(0)
        load_gallery()

    return viewer
