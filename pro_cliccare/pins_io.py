"""Export / import pin profiles as JSON."""

from __future__ import annotations

import json
from pathlib import Path

FORMAT_ID = "pro_cliccare_pins"
FORMAT_VERSION = 1


def export_pins(path: Path | str, pins: list[dict]) -> None:
    """Write pins to *path* as a versioned JSON profile."""
    payload = {
        "format": FORMAT_ID,
        "version": FORMAT_VERSION,
        "pins": [_normalize_pin(p) for p in pins],
    }
    path = Path(path)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(payload, f, indent=2)


def import_pins(path: Path | str) -> list[dict]:
    """Read a pin profile (or bare pin list) from *path*.

    Accepts the versioned format, a legacy dict with a 'nodes' list, or a
    plain JSON list. Raises ValueError on anything else.
    """
    path = Path(path)
    with open(path, "r", encoding="utf-8") as f:
        data = json.load(f)

    if isinstance(data, list):
        raw = data
    elif isinstance(data, dict):
        if data.get("format") not in (None, FORMAT_ID):
            raise ValueError(f"Unsupported pin profile format: {data.get('format')}")
        raw = data.get("pins")
        if raw is None and isinstance(data.get("nodes"), list):
            raw = data["nodes"]
        if not isinstance(raw, list):
            raise ValueError("Pin profile must contain a 'pins' list.")
    else:
        raise ValueError("Pin profile must be a JSON object or list.")

    pins: list[dict] = []
    for item in raw:
        if not isinstance(item, dict):
            raise ValueError("Each pin must be an object.")
        if "x" not in item or "y" not in item:
            raise ValueError("Each pin requires 'x' and 'y' coordinates.")
        pins.append(_normalize_pin(item))
    return pins


def _normalize_pin(p: dict) -> dict:
    """Coerce a raw pin dict to ints/known button; clicks clamped to 0-2."""
    button = str(p.get("button", "left")).lower()
    if button not in ("left", "right"):
        button = "left"
    try:
        clicks = int(p.get("clicks", 0))
    except (TypeError, ValueError):
        clicks = 0
    clicks = max(0, min(2, clicks))
    return {
        "x": int(p["x"]),
        "y": int(p["y"]),
        "button": button,
        "clicks": clicks,
    }
