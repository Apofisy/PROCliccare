"""Application color themes."""

from __future__ import annotations

APP_THEMES: dict[str, dict[str, str]] = {
    "dark": {
        "bg_deep": "#02050a",
        "bg_glass": "#0a121e",
        "cyan_neon": "#00f2ff",
        "orange_neon": "#ff9d00",
        "danger_neon": "#ff2e63",
        "text_main": "#e0f7ff",
        "text_muted": "#5a7a8a",
        "border_neon": "#1a3a5a",
    },
    "light": {
        "bg_deep": "#f0f5f9",
        "bg_glass": "#ffffff",
        "cyan_neon": "#0099cc",
        "orange_neon": "#e68a00",
        "danger_neon": "#cc0033",
        "text_main": "#1a2a3a",
        "text_muted": "#7a8a9a",
        "border_neon": "#d0dce5",
    },
}
