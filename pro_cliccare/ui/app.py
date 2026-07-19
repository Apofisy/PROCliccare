"""Main application shell and orchestration."""

from __future__ import annotations

import json
import logging
import sys
from datetime import datetime
from pathlib import Path
from typing import Callable
import tkinter as tk
from tkinter import filedialog, messagebox

from pro_cliccare.automation.clicker import ClickerEngine, parse_snapshot
from pro_cliccare.automation.recorder import start_recording
from pro_cliccare.automation.screenshots import (
    generate_html_report,
    list_monitors,
    normalize_monitor_indices,
    take_step_screenshot,
)
from pro_cliccare.config import (
    APP_NAME,
    BASE_HEIGHT,
    BASE_WIDTH,
    COMPACT_HEIGHT,
    DEFAULT_HOTKEYS,
    VK_MAP,
    get_resource_path,
    load_config,
    save_config,
)
from pro_cliccare.deps import MSS_AVAILABLE, PIL_AVAILABLE
from pro_cliccare.pins_io import export_pins as write_pins_file
from pro_cliccare.pins_io import import_pins as read_pins_file
from pro_cliccare.themes import APP_THEMES
from pro_cliccare.tray import TrayManager
from pro_cliccare.ui import guide as guide_mod
from pro_cliccare.ui import panels
from pro_cliccare.ui import viewer as viewer_mod
from pro_cliccare.ui.widgets import ProButton
from pro_cliccare.win32 import window as win32_window
from pro_cliccare.logutil import get_log_path
from pro_cliccare.win32.dpi import apply_tk_dpi, get_window_dpi
from pro_cliccare.win32.hotkeys import GlobalHotkey

log = logging.getLogger("pro_cliccare.app")


class ClickerUltra:
    """Main application window and orchestrator.

    Owns the Tk root, all UI state (variables, panels, theme), and the
    long-lived helpers: ClickerEngine (automation), GlobalHotkey
    (system-wide hotkeys), and TrayManager (hide/restore). Delegates
    panel construction to pro_cliccare.ui.panels and Win32 specifics to
    the pro_cliccare.win32 modules.
    """

    def __init__(self, root: tk.Tk):
        self.root = root
        self.config = load_config()

        self.pins: list[dict] = list(self.config.get("pins", []))
        self.running = False
        self.record_steps: list = []
        self.session_log: list = []
        self.session_dir: Path | None = None
        self.last_report: Path | None = None

        raw_sd = self.config.get("master_session_dir")
        self.master_session_dir: Path | None = Path(raw_sd) if raw_sd else None

        self.active_panel = "engine"
        self.compact_mode = False
        self.theme = self.config.get("theme", "dark")
        self.colors = APP_THEMES[self.theme]

        self._guide_window: tk.Toplevel | None = None
        self._viewer_window: tk.Toplevel | None = None
        self.hk_btns: dict[str, tk.Button] = {}
        self._dragging = False
        self.ui_scale = 1.0
        self._last_dpi: int | None = None
        self._dpi_syncing = False

        self.root.title(APP_NAME)
        win32_window.set_icon(self.root, get_resource_path)

        if sys.platform == "win32":
            self.root.after(10, self._safe_remove_borders)

        self.root.configure(bg=self.colors["bg_deep"])
        self.root.attributes("-topmost", self.config["always_on_top"])

        self._create_variables()
        self._build_ui()
        self.apply_transparency()

        pos = self.config.get("window_pos")
        if pos:
            self.root.geometry(f"+{pos['x']}+{pos['y']}")
        else:
            self.root.eval("tk::PlaceWindow . center")

        self.root.update_idletasks()
        self._sync_dpi(force=True)
        self.root.after(400, self._poll_dpi)

        self.tray = TrayManager(
            self.root,
            self.colors,
            on_exit=self.on_close,
            warn=messagebox.showwarning,
            minimize_taskbar=self.minimize_to_taskbar,
        )

        self.clicker = ClickerEngine(
            is_running=lambda: self.running,
            on_finished=self._on_click_loop_finished,
            on_screenshot=self._on_step_screenshot,
            schedule=lambda fn: self.root.after(0, fn),
        )

        self.hotkey = GlobalHotkey(
            callbacks={
                "start": lambda: self._dispatch_hotkey(self.start_clicking),
                "stop": lambda: self._dispatch_hotkey(self.stop_clicking),
                "tray": lambda: self._dispatch_hotkey(self.hide_to_tray),
                "exit": lambda: self._dispatch_hotkey(self.on_close),
            },
            get_hotkeys=lambda: self.config.get("hotkeys", DEFAULT_HOTKEYS),
        )

        self.root.bind("<Map>", self._on_map)

        if self.affinity_var.get():
            self.root.after(100, self.apply_affinity_setting)

        log_path = get_log_path()
        if log_path:
            log.info("Application UI ready. Log file: %s", log_path)

    # ------------------------------------------------------------------
    # Variables
    # ------------------------------------------------------------------

    def _create_variables(self) -> None:
        """Create the Tk variables that back every panel widget."""
        c = self.config
        self.min_var = tk.StringVar(value=str(c["min_delay"]))
        self.max_var = tk.StringVar(value=str(c["max_delay"]))
        self.rounds_var = tk.StringVar(value=str(c["rounds"]))
        self.jitter_en_var = tk.BooleanVar(value=c["jitter_enabled"])
        self.jitter_px_var = tk.StringVar(value=str(c["jitter_pixels"]))
        self.random_order_var = tk.BooleanVar(value=c.get("random_order", False))
        self.always_top_var = tk.BooleanVar(value=c["always_on_top"])
        self.theme_bool_var = tk.BooleanVar(value=self.theme == "light")
        self.record_count_var = tk.StringVar(value="5")
        self.status_var = tk.StringVar(value="SYSTEM READY")
        self.transparency_var = tk.IntVar(value=c.get("transparency", 9))
        self.screenshot_var = tk.BooleanVar(value=c.get("screenshot_enabled", True))
        self.smooth_move_var = tk.BooleanVar(value=c.get("smooth_move", False))
        self.affinity_var = tk.BooleanVar(value=c.get("affinity_enabled", False))
        self.available_monitors: list[dict] = list_monitors()
        self.monitor_vars: dict[int, tk.BooleanVar] = {}
        self.ensure_monitor_vars()

    # ------------------------------------------------------------------
    # UI construction
    # ------------------------------------------------------------------
    def _build_ui(self) -> None:
        """(Re)build the whole window; called on theme or DPI change too."""
        for w in self.root.winfo_children():
            w.destroy()

        main_f = tk.Frame(
            self.root,
            bg=self.colors["bg_deep"],
            highlightbackground=self.colors["cyan_neon"],
            highlightthickness=1,
        )
        main_f.pack(fill="both", expand=True)

        # -- Custom title bar (app name + window buttons) ---------------
        title = tk.Frame(main_f, bg=self.colors["bg_deep"], height=30)
        title.pack(fill="x")
        self._title_bar = title
        tk.Label(
            title,
            text=APP_NAME,
            fg=self.colors["cyan_neon"],
            bg=self.colors["bg_deep"],
            font=("Consolas", 8, "bold"),
        ).pack(side="left", padx=10)

        def _hov(btn, c_hover, c_normal=self.colors["bg_deep"]):
            btn.bind("<Enter>", lambda _e: btn.configure(bg=c_hover))
            btn.bind("<Leave>", lambda _e: btn.configure(bg=c_normal))

        def _tbtn(text, cmd, fg):
            b = tk.Button(
                title,
                text=text,
                command=cmd,
                bg=self.colors["bg_deep"],
                fg=fg,
                bd=0,
                activebackground=fg,
                activeforeground=self.colors["bg_deep"],
                font=("Segoe UI", 10, "bold"),
            )
            b.pack(side="right", padx=5)
            _hov(b, fg)
            return b

        _tbtn("✕", self.on_close, self.colors["danger_neon"])
        _tbtn("—", self.minimize_to_taskbar, self.colors["cyan_neon"])
        _tbtn("?", self.show_info, self.colors["text_muted"])
        self.collapse_btn = _tbtn(
            "▲" if self.compact_mode else "▼",
            self.toggle_compact,
            self.colors["cyan_neon"],
        )

        # -- Status header (status text + START/STOP button) ------------
        header = tk.Frame(main_f, bg=self.colors["bg_deep"])
        header.pack(fill="x", padx=15, pady=5)

        info_f = tk.Frame(header, bg=self.colors["bg_deep"])
        info_f.pack(side="left")
        tk.Label(
            info_f,
            text="IDENTITY STATUS",
            fg=self.colors["text_muted"],
            bg=self.colors["bg_deep"],
            font=("Segoe UI", 7, "bold"),
        ).pack(anchor="w")
        tk.Label(
            info_f,
            textvariable=self.status_var,
            fg=self.colors["cyan_neon"],
            bg=self.colors["bg_deep"],
            font=("Consolas", 10, "bold"),
        ).pack(anchor="w")

        btn_color = (
            self.colors["danger_neon"] if self.running else self.colors["cyan_neon"]
        )
        self.action_btn = ProButton(
            header,
            "STOP" if self.running else "START",
            self.toggle_clicking,
            color=btn_color,
            colors=self.colors,
            width=self.sx(70),
            height=self.sx(30),
        )
        self.action_btn.pack(side="right")

        # -- Glass body: tab strip + footer + panel host -----------------
        glass = tk.Frame(
            main_f,
            bg=self.colors["bg_glass"],
            highlightbackground=self.colors["border_neon"],
            highlightthickness=1,
        )
        glass.pack(fill="both", expand=True, padx=10, pady=10)
        self.glass_f = glass

        tabs = tk.Frame(glass, bg=self.colors["bg_glass"])
        tabs.pack(side="top", fill="x", pady=5)
        for label in ["ENGINE", "PINS"]:
            tk.Button(
                tabs,
                text=label,
                command=lambda n=label.lower(): self._show_panel(n),
                bg=self.colors["bg_glass"],
                fg=self.colors["text_muted"],
                bd=0,
                activebackground=self.colors["bg_deep"],
                activeforeground=self.colors["cyan_neon"],
                font=("Segoe UI", 8, "bold"),
            ).pack(side="left", expand=True)

        # Footer buttons: EXTRA opens the SYS panel, LOG opens the viewer
        footer_f = tk.Frame(glass, bg=self.colors["bg_glass"])
        footer_f.pack(side="bottom", fill="x", padx=10, pady=(0, 10))
        ProButton(
            footer_f,
            "EXTRA",
            lambda: self._show_panel("sys"),
            color=self.colors["danger_neon"],
            colors=self.colors,
            width=self.sx(80),
            height=self.sx(30),
        ).pack(side="left", expand=True, padx=4)
        ProButton(
            footer_f,
            "LOG",
            self.open_custom_report_viewer,
            color=self.colors["orange_neon"],
            colors=self.colors,
            width=self.sx(80),
            height=self.sx(30),
        ).pack(side="left", expand=True, padx=4)

        # Panel host: the active panel (ENGINE / PINS / SYS) renders here
        self.panel_f = tk.Frame(glass, bg=self.colors["bg_glass"])
        self.panel_f.pack(side="top", fill="both", expand=True, padx=10, pady=5)
        self._show_panel(self.active_panel)

        self._apply_window_size()
        self._bind_title_drag()

    def _bind_title_drag(self) -> None:
        """Make the custom title bar drag the borderless window."""
        win32_window.bind_window_drag(
            self._title_bar,
            self.root,
            logger=log,
            can_start=lambda _e: not getattr(self, "_hk_listen", None),
            on_start=lambda _e: setattr(self, "_dragging", True),
            on_end=self._on_drag_complete,
        )

    def _on_drag_complete(self) -> None:
        """Persist the new window position and re-check DPI after a drag."""
        self._dragging = False
        try:
            self.save_config_from_ui(quiet=True)
        except Exception:
            log.exception("save after drag failed")
        self.root.after(250, lambda: self._sync_dpi(force=False))

    def sx(self, px: int) -> int:
        """Scale a 96-DPI pixel value for the current monitor."""
        return max(1, int(round(px * getattr(self, "ui_scale", 1.0))))

    def _apply_window_size(self) -> None:
        """Size the window for the current scale, clamped to the work area."""
        w = self.sx(BASE_WIDTH)
        h = self.sx(COMPACT_HEIGHT if self.compact_mode else BASE_HEIGHT)
        max_h = win32_window.get_work_area_height(self.root, margin=self.sx(48))
        if max_h is not None:
            h = min(h, max_h)
        x = self.root.winfo_x()
        y = self.root.winfo_y()
        if x >= 0 and y >= 0:
            self.root.geometry(f"{w}x{h}+{x}+{y}")
        else:
            self.root.geometry(f"{w}x{h}")

    def _safe_remove_borders(self) -> None:
        """Strip native borders, swallowing errors during early startup."""
        try:
            win32_window.remove_borders(self.root)
        except Exception:
            log.exception("remove_borders failed")

    def _sync_dpi(self, force: bool = False) -> None:
        """Keep UI physical size stable when moving across monitors.

        Fonts are sized in pixels at widget-creation time, so a real DPI
        change requires a full UI rebuild (safe now that drag is pure Tk
        and syncing is deferred until the drag ends).
        """
        if self._dpi_syncing or getattr(self, "_dragging", False):
            return
        try:
            if not self.root.winfo_exists():
                return
            dpi = get_window_dpi(self.root)
        except Exception:
            log.exception("get_window_dpi failed")
            return
        if not force and dpi == self._last_dpi:
            return

        old = self._last_dpi
        self._dpi_syncing = True
        try:
            self._last_dpi = dpi
            self.ui_scale = apply_tk_dpi(self.root, dpi)
            log.info("DPI %s → %s (ui_scale=%.2f)", old, dpi, self.ui_scale)
            self._apply_window_size()
            if old is not None and old != dpi:
                # Rebuild widgets so fonts pick up the new scale
                self.root.after(50, self._rebuild_for_dpi)
        except Exception:
            log.exception("DPI sync failed")
        finally:
            self._dpi_syncing = False

    def _rebuild_for_dpi(self) -> None:
        """Recreate the UI after a DPI change (deferred until it is safe)."""
        try:
            if not self.root.winfo_exists():
                return
            if getattr(self, "_dragging", False) or getattr(self, "_hk_listen", None):
                # Mid-drag or mid-hotkey-bind: retry shortly
                self.root.after(300, self._rebuild_for_dpi)
                return
            log.info("Rebuilding UI for DPI %s", self._last_dpi)
            self._build_ui()
            if sys.platform == "win32":
                self.root.after(80, self._safe_remove_borders)
                if self.affinity_var.get():
                    self.root.after(120, self.apply_affinity_setting)
        except Exception:
            log.exception("UI rebuild after DPI change failed")

    def _poll_dpi(self) -> None:
        """Periodically re-check DPI (catches monitor changes without a drag)."""
        try:
            if self.root.winfo_exists():
                self._sync_dpi(force=False)
                self.root.after(400, self._poll_dpi)
        except Exception:
            log.exception("DPI poll failed")

    def toggle_compact(self) -> None:
        """Collapse the window to the title/status strip, or expand it back."""
        if getattr(self, "_hk_listen", None):
            return
        self.compact_mode = not self.compact_mode
        if self.compact_mode:
            self.glass_f.pack_forget()
            self.collapse_btn.configure(text="▲")
        else:
            self.glass_f.pack(fill="both", expand=True, padx=10, pady=10)
            self.collapse_btn.configure(text="▼")
        self._apply_window_size()

    def _show_panel(self, name: str) -> None:
        """Switch the panel host to 'engine', 'pins', or 'sys'."""
        if getattr(self, "_hk_listen", None):
            return
        self.active_panel = name
        for w in self.panel_f.winfo_children():
            w.destroy()
        if name == "engine":
            panels.build_engine_panel(self)
        elif name == "pins":
            panels.build_pins_panel(self)
        elif name == "sys":
            panels.build_sys_panel(self)

    # ------------------------------------------------------------------
    # Theme / system
    # ------------------------------------------------------------------
    def change_theme(self) -> None:
        """Apply the dark/light theme from the toggle and rebuild the UI."""
        self.theme = "light" if self.theme_bool_var.get() else "dark"
        self.colors = APP_THEMES[self.theme]
        self.tray.colors = self.colors
        self.root.configure(bg=self.colors["bg_deep"])
        self._build_ui()
        self.save_config_from_ui()

    def update_sys(self) -> None:
        """Apply the always-on-top toggle and persist it."""
        self.root.attributes("-topmost", self.always_top_var.get())
        self.save_config_from_ui()

    def apply_affinity_setting(self) -> None:
        """Toggle capture-hiding (display affinity); skips redundant calls."""
        enabled = self.affinity_var.get()
        if getattr(self, "_last_affinity_applied", None) == enabled:
            return
        self._last_affinity_applied = enabled
        win32_window.apply_affinity(self.root, enabled)
        self.save_config_from_ui()

    def apply_transparency(self, _event=None) -> None:
        """Apply the transparency slider (1-10) to the main and guide windows."""
        alpha = max(0.3, self.transparency_var.get() / 10.0)
        self.root.attributes("-alpha", alpha)
        if self._guide_window and self._guide_window.winfo_exists():
            self._guide_window.attributes("-alpha", alpha)

    # ------------------------------------------------------------------
    # Config
    # ------------------------------------------------------------------
    def save_config_from_ui(self, *, quiet: bool = False) -> bool:
        """Persist UI state. Returns False if validation fails."""
        try:
            min_d = float(self.min_var.get())
            max_d = float(self.max_var.get())
        except ValueError:
            if not quiet:
                messagebox.showerror(
                    "SAVE ERROR", "Min/Max Delay must be numbers."
                )
            return False

        if min_d > max_d:
            if not quiet:
                messagebox.showerror(
                    "SAVE ERROR",
                    "Min Delay must be less than or equal to Max Delay.",
                )
            return False

        try:
            rounds = int(self.rounds_var.get())
            jitter_px = int(self.jitter_px_var.get())
        except ValueError:
            if not quiet:
                messagebox.showerror(
                    "SAVE ERROR", "Rounds and Jitter PX must be integers."
                )
            return False

        try:
            self.config.update(
                {
                    "min_delay": min_d,
                    "max_delay": max_d,
                    "rounds": rounds,
                    "jitter_enabled": self.jitter_en_var.get(),
                    "jitter_pixels": jitter_px,
                    "random_order": self.random_order_var.get(),
                    "smooth_move": self.smooth_move_var.get(),
                    "always_on_top": self.always_top_var.get(),
                    "transparency": self.transparency_var.get(),
                    "pins": self.pins,
                    "theme": self.theme,
                    "screenshot_enabled": self.screenshot_var.get(),
                    "screenshot_monitors": self.get_selected_monitors(),
                    "affinity_enabled": self.affinity_var.get(),
                    "master_session_dir": (
                        str(self.master_session_dir)
                        if self.master_session_dir
                        else None
                    ),
                    "window_pos": {
                        "x": self.root.winfo_x(),
                        "y": self.root.winfo_y(),
                    },
                }
            )
            save_config(self.config)
            if not quiet:
                self.status_var.set("CONFIG SAVED")
                self.root.after(
                    2000,
                    lambda: self.status_var.set(
                        "SYSTEM RUNNING" if self.running else "SYSTEM READY"
                    ),
                )
            return True
        except OSError as e:
            if not quiet:
                messagebox.showerror(
                    "SAVE ERROR", f"Could not save configuration:\n{e}"
                )
            return False

    # ------------------------------------------------------------------
    # Automation
    # ------------------------------------------------------------------
    def toggle_clicking(self) -> None:
        """START/STOP button entry point."""
        if getattr(self, "_hk_listen", None):
            return
        if self.running:
            self.stop_clicking()
        else:
            self.start_clicking()

    def start_clicking(self) -> None:
        """Validate settings, prepare the session dir, and start the engine."""
        if self.running:
            return
        if not self.pins:
            messagebox.showwarning(
                "NO PINS", "Record at least one pin first."
            )
            return

        snapshot, err = parse_snapshot(
            self.min_var.get(),
            self.max_var.get(),
            self.rounds_var.get(),
            self.jitter_en_var.get(),
            self.jitter_px_var.get(),
            self.random_order_var.get(),
            self.screenshot_var.get(),
            self.pins,
            self.get_selected_monitors(),
            self.smooth_move_var.get(),
        )
        if err or snapshot is None:
            messagebox.showerror("INPUT ERROR", f"{err}\nAutomation aborted.")
            return

        if snapshot.screenshot_enabled:
            if not MSS_AVAILABLE:
                messagebox.showerror(
                    "LIBRARY MISSING",
                    "The 'mss' library is not installed.\nRun: pip install mss",
                )
                return
            if not PIL_AVAILABLE:
                messagebox.showerror(
                    "LIBRARY MISSING",
                    "Pillow is not installed.\nRun: pip install Pillow",
                )
                return
            if not self.master_session_dir:
                target = filedialog.askdirectory(
                    title="SELECT MASTER FOLDER FOR TRACES"
                )
                if not target:
                    return
                self.master_session_dir = Path(target)
                self.save_config_from_ui(quiet=True)

            timestamp = datetime.now().strftime("%Y-%m-%d_%H-%M-%S")
            self.session_dir = self.master_session_dir / f"Session_{timestamp}"
            self.session_dir.mkdir(parents=True, exist_ok=True)
            self.record_steps = []
            self.session_log = []

        self.running = True
        self.status_var.set("SYSTEM RUNNING")
        self.action_btn.configure(text="STOP", color=self.colors["danger_neon"])
        self.clicker.start(snapshot)

    def stop_clicking(self) -> None:
        """Signal the click loop to stop and restore the idle UI state."""
        self.clicker.stop()
        self.running = False
        self.status_var.set("SYSTEM READY")
        self.action_btn.configure(text="START", color=self.colors["cyan_neon"])
        self.root.deiconify()

    def _on_click_loop_finished(self) -> None:
        """Engine callback: stop, then generate/open the HTML report if any."""
        steps = list(self.record_steps)
        session = self.session_dir
        screenshots_on = self.screenshot_var.get()
        self.stop_clicking()
        if screenshots_on and steps and session:
            report = generate_html_report(session, steps, self.colors)
            if report:
                self.last_report = report
                self.root.after(100, self.open_custom_report_viewer)

    def ensure_monitor_vars(self, *, refresh: bool = False) -> None:
        """Build checkbox vars from config and currently attached displays."""
        if refresh or not self.available_monitors:
            self.available_monitors = list_monitors()
        saved = normalize_monitor_indices(
            self.config.get("screenshot_monitors", [0])
        )
        # Prefer live checkbox state when vars already exist
        live = [i for i, v in self.monitor_vars.items() if v.get()]
        if live:
            saved = normalize_monitor_indices(live)

        valid_ids = {m["index"] for m in self.available_monitors}
        for mon in self.available_monitors:
            idx = mon["index"]
            if idx not in self.monitor_vars:
                if 0 in saved:
                    checked = idx == 0
                else:
                    checked = idx in saved
                self.monitor_vars[idx] = tk.BooleanVar(value=checked)
        for idx in list(self.monitor_vars):
            if idx not in valid_ids:
                del self.monitor_vars[idx]
        if not any(v.get() for v in self.monitor_vars.values()):
            if 0 in self.monitor_vars:
                self.monitor_vars[0].set(True)

    def get_selected_monitors(self) -> list[int]:
        """Return the normalized monitor indices chosen in the UI."""
        if not self.monitor_vars:
            self.ensure_monitor_vars(refresh=True)
        selected = [i for i, v in self.monitor_vars.items() if v.get()]
        return normalize_monitor_indices(selected)

    def on_monitor_toggle(self, index: int) -> None:
        """All displays is exclusive; individual monitors are multi-select."""
        var = self.monitor_vars.get(index)
        if var is None:
            return
        if index == 0 and var.get():
            for i, v in self.monitor_vars.items():
                if i != 0:
                    v.set(False)
        elif index != 0 and var.get():
            if 0 in self.monitor_vars:
                self.monitor_vars[0].set(False)
        if not any(v.get() for v in self.monitor_vars.values()):
            # Keep at least one selection
            if 0 in self.monitor_vars:
                self.monitor_vars[0].set(True)
            elif self.monitor_vars:
                next(iter(self.monitor_vars.values())).set(True)
        self.save_config_from_ui()

    def _on_step_screenshot(self, index: int, monitors: list[int]) -> None:
        """Engine callback: capture the selected monitors for one step."""
        if not self.session_dir:
            return
        take_step_screenshot(
            self.session_dir,
            index,
            self.record_steps,
            self.session_log,
            monitors=monitors,
            on_status=lambda msg: self.root.after(
                0, lambda: self.status_var.set(msg)
            ),
        )

    # ------------------------------------------------------------------
    # Recording / pins I/O
    # ------------------------------------------------------------------
    def start_recording(self) -> None:
        """Start the pin-recording overlay for N pins (default 5)."""
        try:
            total = int(self.record_count_var.get())
        except ValueError:
            total = 5
        if total < 1:
            total = 1

        def on_done(pins: list[dict]):
            self.pins = pins
            self._show_panel("pins")
            self.save_config_from_ui()

        def on_cancel(old_pins: list[dict]):
            self.pins = old_pins
            self._show_panel("pins")

        start_recording(
            self.root,
            self.colors,
            total,
            self.pins,
            on_done,
            on_cancel,
            self._show_click_feedback,
        )

    def remove_pin(self, idx: int) -> None:
        """Delete one pin and refresh the PINS panel."""
        self.pins.pop(idx)
        self._show_panel("pins")
        self.save_config_from_ui()

    def clear_pins(self) -> None:
        """Delete all pins and refresh the PINS panel."""
        self.pins = []
        self._show_panel("pins")
        self.save_config_from_ui()

    def export_pins(self) -> None:
        """Save the current pins to a JSON profile chosen by the user."""
        if not self.pins:
            messagebox.showwarning("NO PINS", "There are no pins to export.")
            return
        path = filedialog.asksaveasfilename(
            title="Export Pins",
            defaultextension=".json",
            filetypes=[("Pin profile", "*.json"), ("All files", "*.*")],
            initialfile="pins_profile.json",
        )
        if not path:
            return
        try:
            write_pins_file(path, self.pins)
            self.status_var.set("PINS EXPORTED")
            self.root.after(
                2000,
                lambda: self.status_var.set(
                    "SYSTEM RUNNING" if self.running else "SYSTEM READY"
                ),
            )
        except OSError as e:
            messagebox.showerror("EXPORT ERROR", str(e))

    def import_pins(self) -> None:
        """Load pins from a JSON profile, replacing the current set."""
        path = filedialog.askopenfilename(
            title="Import Pins",
            filetypes=[("Pin profile", "*.json"), ("All files", "*.*")],
        )
        if not path:
            return
        if self.pins and not messagebox.askyesno(
            "REPLACE PINS",
            "Importing will replace your current pins.\nContinue?",
        ):
            return
        try:
            self.pins = read_pins_file(path)
            self._show_panel("pins")
            self.save_config_from_ui()
            self.status_var.set(f"IMPORTED {len(self.pins)} PINS")
            self.root.after(
                2000,
                lambda: self.status_var.set(
                    "SYSTEM RUNNING" if self.running else "SYSTEM READY"
                ),
            )
        except (OSError, ValueError, json.JSONDecodeError) as e:
            messagebox.showerror("IMPORT ERROR", str(e))

    # ------------------------------------------------------------------
    # Viewer / guide
    # ------------------------------------------------------------------
    def open_custom_report_viewer(self) -> None:
        """Open (or focus) the session report viewer window."""
        win = viewer_mod.open_report_viewer(
            self.root,
            self.colors,
            self.master_session_dir,
            self._viewer_window,
        )
        if win is not None:
            self._viewer_window = win

    def show_info(self) -> None:
        """Open (or focus) the quick-start guide window."""
        self._guide_window = guide_mod.show_guide(
            self.root,
            self.colors,
            self._guide_window,
            self.apply_transparency,
        )

    # ------------------------------------------------------------------
    # Hotkeys
    # ------------------------------------------------------------------
    def _dispatch_hotkey(self, action: Callable[[], None]) -> None:
        """Run a hotkey callback on the UI thread unless rebinding."""
        if getattr(self, "_hk_listen", None):
            return
        self.root.after(0, action)

    # Fixed display/order for modifiers
    _MOD_ORDER = ("CTRL", "ALT", "SHIFT", "WIN")

    # Modifier keysyms (uppercased) → canonical modifier name
    _MOD_KEYSYMS = {
        "CONTROL_L": "CTRL", "CONTROL_R": "CTRL",
        "ALT_L": "ALT", "ALT_R": "ALT",
        "SHIFT_L": "SHIFT", "SHIFT_R": "SHIFT",
        "WIN_L": "WIN", "WIN_R": "WIN",
        "SUPER_L": "WIN", "SUPER_R": "WIN",
        "META_L": "WIN", "META_R": "WIN",
    }

    @staticmethod
    def _mods_from_state(state: int) -> set[str]:
        """Decode Tk event.state bits into modifier names."""
        # Windows Tk state bits: 0x1=Shift, 0x4=Control, 0x20000=Alt.
        # NOTE: 0x8 is Num Lock on Windows (NOT Alt) — do not map it.
        mods: set[str] = set()
        if state & 0x4:
            mods.add("CTRL")
        if state & 0x1:
            mods.add("SHIFT")
        if state & 0x20000:
            mods.add("ALT")
        return mods

    @classmethod
    def _order_mods(cls, mods: set[str]) -> list[str]:
        """Sort modifiers into the fixed CTRL/ALT/SHIFT/WIN display order."""
        return [m for m in cls._MOD_ORDER if m in mods]

    @staticmethod
    def _format_hotkey_display(mods: list[str], key: str | None = None) -> str:
        """Render e.g. 'CTRL + ALT + S' for buttons and status text."""
        parts = list(mods)
        if key:
            parts.append(key)
        return " + ".join(parts) if parts else "..."

    def _set_hk_listen_ui(self, *, enabled: bool) -> None:
        """Enable/disable main controls while rebinding a hotkey."""
        state = "normal" if enabled else "disabled"
        try:
            self.action_btn.configure(state=state)
        except Exception:
            pass

    def get_hk_text(self, act: str) -> str:
        """Display text for the configured hotkey of an action."""
        h = self.config.get("hotkeys", DEFAULT_HOTKEYS).get(
            act, DEFAULT_HOTKEYS[act]
        )
        return self._format_hotkey_display(h.get("mod", []), h.get("key"))

    def _cancel_hk_listen(self, *, resume_hotkeys: bool = True) -> None:
        """End an in-progress hotkey bind session (if any)."""
        session = getattr(self, "_hk_listen", None)
        if not session:
            return
        self._hk_listen = None
        try:
            self.root.grab_release()
        except Exception:
            pass
        for event, handler in (
            ("<KeyPress>", session.get("key_handler")),
            ("<KeyRelease>", session.get("release_handler")),
        ):
            try:
                if handler:
                    self.root.unbind(event, handler)
                else:
                    self.root.unbind(event)
            except Exception:
                try:
                    self.root.unbind(event)
                except Exception:
                    pass
        btn = session.get("btn")
        act = session.get("act")
        if btn and act and btn.winfo_exists():
            btn.configure(
                text=self.get_hk_text(act), fg=self.colors["cyan_neon"]
            )
        self._set_hk_listen_ui(enabled=True)
        if resume_hotkeys:
            self.hotkey.resume()
        self.root.focus_set()

    def start_hk_listen(self, act: str) -> None:
        """Listen for a new global hotkey. Esc cancels."""
        if act not in self.hk_btns:
            return
        # Toggle off if the same row is clicked again
        if getattr(self, "_hk_listen", None):
            prev = self._hk_listen
            self._cancel_hk_listen()
            if prev.get("act") == act:
                self.status_var.set("HOTKEY CANCELLED")
                self.root.after(
                    2000,
                    lambda: self.status_var.set(
                        "SYSTEM RUNNING" if self.running else "SYSTEM READY"
                    ),
                )
                return

        btn = self.hk_btns[act]
        btn.configure(text="...", fg=self.colors["danger_neon"])
        self.status_var.set("PRESS MODIFIERS / KEY — ESC CANCELS")
        # Block callbacks immediately; unregister globals on the hotkey thread.
        self._hk_listen = {"act": act, "btn": btn, "key_handler": None}
        self.hotkey.suspend()
        self._set_hk_listen_ui(enabled=False)

        # Modifiers currently held, tracked by their own key events because
        # e.state does not yet include the modifier being pressed, and the
        # Win key is never reported in e.state on Windows.
        held: set[str] = set()

        def _finish_cancel():
            self._cancel_hk_listen()
            self.status_var.set("HOTKEY CANCELLED")
            self.root.after(
                2000,
                lambda: self.status_var.set(
                    "SYSTEM RUNNING" if self.running else "SYSTEM READY"
                ),
            )

        def _finish_bound(key: str, mods: list[str]):
            self.config.setdefault("hotkeys", {})[act] = {
                "mod": mods,
                "key": key,
            }
            self.save_config_from_ui(quiet=True)
            self._cancel_hk_listen()
            self.hotkey.update_hotkeys()
            if btn.winfo_exists():
                btn.configure(
                    text=self.get_hk_text(act), fg=self.colors["cyan_neon"]
                )
            self.status_var.set("HOTKEY BOUND")
            self.root.after(
                2000,
                lambda: self.status_var.set(
                    "SYSTEM RUNNING" if self.running else "SYSTEM READY"
                ),
            )

        # Nested handlers: _on_key binds or cancels, _on_key_release keeps
        # the live modifier display accurate while keys are held.
        def _current_mods(state: int) -> list[str]:
            return self._order_mods(self._mods_from_state(state) | held)

        def _show_live(mods: list[str], key: str | None = None) -> None:
            label = self._format_hotkey_display(mods, key)
            if btn.winfo_exists():
                btn.configure(text=label, fg=self.colors["danger_neon"])
            self.status_var.set(f"RECORDING: {label} — ESC CANCELS")

        def _on_key(e):
            if not getattr(self, "_hk_listen", None):
                return
            key = e.keysym.upper()
            state = int(e.state)
            if key in ("ESCAPE", "ESC"):
                _finish_cancel()
                return "break"
            mod = self._MOD_KEYSYMS.get(key)
            if mod:
                held.add(mod)
                _show_live(_current_mods(state))
                return "break"
            if key not in VK_MAP:
                return "break"
            mods = _current_mods(state)
            _show_live(mods, key)
            _finish_bound(key, mods)
            return "break"

        def _on_key_release(e):
            if not getattr(self, "_hk_listen", None):
                return
            mod = self._MOD_KEYSYMS.get(e.keysym.upper())
            if mod:
                held.discard(mod)
                # e.state still contains the modifier being released
                mods = (self._mods_from_state(int(e.state)) | held) - {mod}
                _show_live(self._order_mods(mods))
            return "break"

        try:
            self.root.grab_set()
        except Exception:
            pass
        self.root.focus_force()
        handler_id = self.root.bind("<KeyPress>", _on_key, add="+")
        release_id = self.root.bind("<KeyRelease>", _on_key_release, add="+")
        self._hk_listen = {
            "act": act,
            "btn": btn,
            "key_handler": handler_id,
            "release_handler": release_id,
        }

    # ------------------------------------------------------------------
    # Tray / feedback / window
    # ------------------------------------------------------------------
    def hide_to_tray(self) -> None:
        """Toggle between hidden-in-tray and visible."""
        self.tray.toggle()

    def _show_click_feedback(self, x: int, y: int) -> None:
        """Flash a fading ring at (x, y) when a pin is recorded."""
        f = tk.Toplevel()
        f.overrideredirect(True)
        f.geometry(f"40x40+{int(x) - 20}+{int(y) - 20}")
        f.attributes("-topmost", True, "-alpha", 0.7)
        f.configure(bg="black")
        if sys.platform == "win32":
            f.wm_attributes("-transparentcolor", "black")
        c = tk.Canvas(f, width=40, height=40, bg="black", highlightthickness=0)
        c.pack()
        c.create_oval(5, 5, 35, 35, outline=self.colors["cyan_neon"], width=3)

        def _fade(alpha: float):
            if alpha <= 0:
                f.destroy()
                return
            try:
                f.attributes("-alpha", alpha)
                f.after(40, lambda: _fade(alpha - 0.1))
            except Exception:
                pass

        _fade(0.7)

    def on_close(self) -> None:
        """Save config, tear down tray/hotkeys, and exit the process."""
        self._cancel_hk_listen()
        self.running = False
        self.save_config_from_ui(quiet=True)
        self.tray.stop()
        self.hotkey.stop()
        self.root.destroy()
        sys.exit(0)

    def minimize_to_taskbar(self) -> None:
        """Plain minimize (fallback when the tray is unavailable)."""
        self.root.iconify()

    def _on_map(self, event) -> None:
        """Re-apply DPI and capture-affinity when the root window (re)appears."""
        try:
            if event.widget != self.root:
                return
            if not getattr(self, "_dragging", False):
                self._sync_dpi(force=False)
            if self.affinity_var.get():
                win32_window.apply_affinity(self.root, True)
        except Exception:
            log.exception("Map handler failed")
