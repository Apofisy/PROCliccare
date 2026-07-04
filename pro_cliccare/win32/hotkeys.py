"""Global hotkey service (Win32 message loop in a background thread)."""

from __future__ import annotations

import ctypes
import sys
import threading
from typing import Callable

from pro_cliccare.config import DEFAULT_HOTKEYS, MOD_MAP, VK_MAP
from pro_cliccare.win32.mouse import (
    WM_APP_REHOOK,
    WM_APP_SUSPEND,
    WM_HOTKEY,
    WM_QUIT,
    Msg,
    kernel32,
    user32,
)

# Hotkey IDs
HK_START = 0x5150
HK_STOP = 0x5151
HK_TRAY = 0x5152
HK_EXIT = 0x5153

HOTKEY_ACTIONS = ("start", "stop", "tray", "exit")
HOTKEY_IDS = {
    "start": HK_START,
    "stop": HK_STOP,
    "tray": HK_TRAY,
    "exit": HK_EXIT,
}


class GlobalHotkey:
    """Runs a Win32 message loop in a background thread for global hotkeys."""

    def __init__(self, callbacks: dict[str, Callable[[], None]], get_hotkeys: Callable[[], dict]):
        """Start the hotkey thread.

        *callbacks* maps action names to handlers; the app wraps each
        handler so it is marshalled onto the Tk UI thread (root.after).
        *get_hotkeys* returns the current bindings from config.
        """
        self.callbacks = callbacks
        self.get_hotkeys = get_hotkeys
        self.thread_id = 0
        self._stopping = threading.Event()
        self.active_hotkeys: dict[int, bool] = {}
        threading.Thread(target=self._run, daemon=True).start()

    def stop(self) -> None:
        """Terminate the message loop (used on app exit)."""
        self._stopping.set()
        if sys.platform == "win32" and user32 and self.thread_id:
            user32.PostThreadMessageW(self.thread_id, WM_QUIT, 0, 0)

    def update_hotkeys(self) -> None:
        """Ask the hotkey thread to re-register bindings from config."""
        if sys.platform == "win32" and user32 and self.thread_id:
            user32.PostThreadMessageW(self.thread_id, WM_APP_REHOOK, 0, 0)

    def suspend(self) -> None:
        """Unregister all hotkeys (e.g. while rebinding)."""
        if sys.platform == "win32" and user32 and self.thread_id:
            user32.PostThreadMessageW(self.thread_id, WM_APP_SUSPEND, 0, 0)

    def resume(self) -> None:
        """Re-register hotkeys after suspend."""
        self.update_hotkeys()

    def _run(self) -> None:
        if sys.platform != "win32" or user32 is None or kernel32 is None:
            return
        self.thread_id = kernel32.GetCurrentThreadId()
        self._register_all()
        msg = Msg()
        while not self._stopping.is_set():
            if user32.GetMessageW(ctypes.byref(msg), None, 0, 0) <= 0:
                break
            if msg.message == WM_APP_REHOOK:
                self._register_all()
            elif msg.message == WM_APP_SUSPEND:
                self._unregister_all()
            elif msg.message == WM_HOTKEY:
                action_map = {
                    HK_START: "start",
                    HK_STOP: "stop",
                    HK_TRAY: "tray",
                    HK_EXIT: "exit",
                }
                act = action_map.get(msg.wParam)
                if act and act in self.callbacks:
                    cb = self.callbacks[act]
                    # Runs on the hotkey thread; the app-provided wrapper
                    # marshals the real action to the UI thread.
                    cb()

    def _register_all(self) -> None:
        self._unregister_all()
        if user32 is None:
            return
        cfg = self.get_hotkeys()
        for act, hid in HOTKEY_IDS.items():
            d = cfg.get(act, DEFAULT_HOTKEYS[act])
            mods = sum(MOD_MAP.get(m, 0) for m in d.get("mod", []))
            vk = VK_MAP.get(str(d.get("key", "")).upper(), 0)
            if vk:
                user32.RegisterHotKey(None, hid, mods, vk)
                self.active_hotkeys[hid] = True

    def _unregister_all(self) -> None:
        if user32 is None:
            return
        for hid in list(self.active_hotkeys):
            user32.UnregisterHotKey(None, hid)
        self.active_hotkeys.clear()
