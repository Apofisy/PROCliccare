"""Configuration load/save and defaults."""

from __future__ import annotations

import json
import os
import sys
from pathlib import Path

APP_NAME = "PRO CLICCARE v1.0"
# Logical sizes at 96 DPI (100% scaling); scaled at runtime for other DPIs.
BASE_WIDTH = 260
BASE_HEIGHT = 480
COMPACT_HEIGHT = 78


DEFAULT_HOTKEYS: dict[str, dict] = {
    "start": {"mod": ["CTRL", "ALT"], "key": "S"},
    "stop": {"mod": ["CTRL", "ALT"], "key": "Q"},
    "tray": {"mod": ["CTRL", "ALT"], "key": "T"},
    "exit": {"mod": ["CTRL", "ALT"], "key": "E"},
}

DEFAULT_CONFIG: dict = {
    "min_delay": 0.25,
    "max_delay": 0.75,
    "rounds": 1,
    "jitter_enabled": False,
    "jitter_pixels": 2,
    "random_order": False,
    "smooth_move": False,
    "theme": "dark",
    "always_on_top": True,
    "transparency": 9,
    "window_pos": None,
    "master_session_dir": None,
    "screenshot_enabled": True,
    "screenshot_monitors": [0],
    "affinity_enabled": False,
    "hotkeys": dict(DEFAULT_HOTKEYS),
    "pins": [],
}

MOD_MAP = {"CTRL": 0x0002, "ALT": 0x0001, "SHIFT": 0x0004, "WIN": 0x0008}
VK_MAP = {chr(i): i for i in range(65, 91)}
VK_MAP.update({str(i): 0x30 + i for i in range(10)})
for _fi in range(1, 13):
    VK_MAP[f"F{_fi}"] = 0x6F + _fi


def get_app_dir() -> Path:
    """Directory containing the executable (frozen) or project root (dev)."""
    if getattr(sys, "frozen", False):
        return Path(sys.executable).resolve().parent
    return Path(__file__).resolve().parent.parent


def get_resource_path(relative_path: str) -> str:
    """Resolve a resource path (PyInstaller-compatible)."""
    if hasattr(sys, "_MEIPASS"):
        return os.path.join(sys._MEIPASS, relative_path)
    return str(get_app_dir() / relative_path)


def is_onefile_frozen() -> bool:
    """True for a PyInstaller one-file build (no _internal folder beside the exe)."""
    if not getattr(sys, "frozen", False):
        return False
    if not hasattr(sys, "_MEIPASS"):
        return False
    return not (get_app_dir() / "_internal").is_dir()


def is_portable_mode() -> bool:
    """True when config should live next to the exe instead of LocalAppData.

    Enabled by the PRO_CLICCARE_PORTABLE env var, a portable.flag file
    beside the executable, or a one-file frozen build.
    """
    if os.environ.get("PRO_CLICCARE_PORTABLE", "").strip() in ("1", "true", "True", "yes"):
        return True
    if (get_app_dir() / "portable.flag").is_file():
        return True
    # Single-file portable exe: config lives in ./data next to the .exe
    return is_onefile_frozen()


def _legacy_temp_config_path() -> Path:
    return Path(os.getenv("TEMP", os.getenv("TMP", str(Path.home())))) / "ProCliccare" / "config.json"


def resolve_config_paths() -> tuple[Path, Path]:
    """Return (CONFIG_DIR, CONFIG_PATH) based on portable / installed / dev mode."""
    if is_portable_mode():
        config_dir = get_app_dir() / "data"
        return config_dir, config_dir / "config.json"

    local = os.getenv("LOCALAPPDATA") or str(Path.home() / "AppData" / "Local")
    config_dir = Path(local) / "ProCliccare"
    return config_dir, config_dir / "config.json"


CONFIG_DIR, CONFIG_PATH = resolve_config_paths()


def _migrate_pins(cfg: dict) -> None:
    """Prefer pins; fall back to legacy nodes key."""
    if "pins" not in cfg or cfg.get("pins") is None:
        if "nodes" in cfg and isinstance(cfg["nodes"], list):
            cfg["pins"] = list(cfg["nodes"])
        else:
            cfg["pins"] = []
    cfg.pop("nodes", None)


def load_config() -> dict:
    """Load config from disk, merging with defaults (including new keys)."""
    global CONFIG_DIR, CONFIG_PATH
    CONFIG_DIR, CONFIG_PATH = resolve_config_paths()

    cfg = dict(DEFAULT_CONFIG)
    cfg["hotkeys"] = {k: dict(v) for k, v in DEFAULT_HOTKEYS.items()}
    cfg["pins"] = []

    path = CONFIG_PATH
    # One-time migrate from old TEMP location when using LocalAppData
    if not path.exists() and not is_portable_mode():
        legacy = _legacy_temp_config_path()
        if legacy.exists():
            path = legacy

    if path.exists():
        try:
            with open(path, "r", encoding="utf-8") as f:
                loaded = json.load(f)
            hotkeys = loaded.pop("hotkeys", None)
            cfg.update(loaded)
            if isinstance(hotkeys, dict):
                merged = {k: dict(v) for k, v in DEFAULT_HOTKEYS.items()}
                for act, binding in hotkeys.items():
                    if isinstance(binding, dict) and "key" in binding:
                        merged[act] = {
                            "mod": list(binding.get("mod", [])),
                            "key": binding["key"],
                        }
                cfg["hotkeys"] = merged
        except (json.JSONDecodeError, OSError) as e:
            print(f"[!] Config load failed ({e}), using defaults.")

    _migrate_pins(cfg)
    cfg.pop("start_with_windows", None)
    return cfg


def save_config(config: dict) -> None:
    """Write config dict to disk."""
    global CONFIG_DIR, CONFIG_PATH
    CONFIG_DIR, CONFIG_PATH = resolve_config_paths()
    data = dict(config)
    _migrate_pins(data)
    CONFIG_DIR.mkdir(parents=True, exist_ok=True)
    with open(CONFIG_PATH, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
    print(f"[*] CONFIG SAVED → {CONFIG_PATH}")
