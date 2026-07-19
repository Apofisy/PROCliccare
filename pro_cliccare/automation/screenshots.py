"""Session screenshots and HTML report generation."""

from __future__ import annotations

import logging
import os
import sys
from datetime import datetime
from pathlib import Path
from typing import Callable

from pro_cliccare.deps import MSS_AVAILABLE, PIL_AVAILABLE, Image, mss

log = logging.getLogger("pro_cliccare.screenshots")


def _list_monitors_win32() -> list[dict]:
    """Enumerate displays via Win32 (listing only; indices match mss 1..N)."""
    if sys.platform != "win32":
        return []
    try:
        import ctypes
        from ctypes import wintypes

        user32 = ctypes.windll.user32

        class RECT(ctypes.Structure):
            _fields_ = [
                ("left", wintypes.LONG),
                ("top", wintypes.LONG),
                ("right", wintypes.LONG),
                ("bottom", wintypes.LONG),
            ]

        monitors: list[dict] = []

        def _callback(hmonitor, hdc, lprect, lparam):
            r = ctypes.cast(lprect, ctypes.POINTER(RECT)).contents
            w = int(r.right - r.left)
            h = int(r.bottom - r.top)
            monitors.append({"width": w, "height": h, "left": r.left, "top": r.top})
            return 1

        MonitorEnumProc = ctypes.WINFUNCTYPE(
            ctypes.c_int,
            wintypes.HMONITOR,
            wintypes.HDC,
            ctypes.POINTER(RECT),
            wintypes.LPARAM,
        )
        user32.EnumDisplayMonitors(0, 0, MonitorEnumProc(_callback), 0)

        if not monitors:
            return []

        # Virtual desktop bounds
        min_l = min(m["left"] for m in monitors)
        min_t = min(m["top"] for m in monitors)
        max_r = max(m["left"] + m["width"] for m in monitors)
        max_b = max(m["top"] + m["height"] for m in monitors)
        vw, vh = max_r - min_l, max_b - min_t

        result = [
            {
                "index": 0,
                "label": f"All displays ({vw}x{vh})",
                "width": vw,
                "height": vh,
            }
        ]
        for i, m in enumerate(monitors, start=1):
            result.append(
                {
                    "index": i,
                    "label": f"Monitor {i} ({m['width']}x{m['height']})",
                    "width": m["width"],
                    "height": m["height"],
                }
            )
        return result
    except Exception as e:
        log.warning("Win32 monitor enum failed: %s", e)
        return []


def list_monitors() -> list[dict]:
    """Return available capture targets.

    Index 0 is the full virtual desktop (all displays).
    Indices 1..N are individual monitors (mss convention).
    """
    result: list[dict] = []

    if MSS_AVAILABLE and mss is not None:
        try:
            with mss.mss() as sct:
                for i, mon in enumerate(sct.monitors):
                    w, h = mon.get("width", 0), mon.get("height", 0)
                    if i == 0:
                        label = f"All displays ({w}x{h})"
                    else:
                        label = f"Monitor {i} ({w}x{h})"
                    result.append(
                        {"index": i, "label": label, "width": w, "height": h}
                    )
        except Exception as e:
            log.warning("mss monitor list failed: %s", e)
            result = []

    if len(result) <= 1:
        win32_list = _list_monitors_win32()
        if len(win32_list) > len(result):
            log.info(
                "Using Win32 monitor list (%d entries); mss had %d",
                len(win32_list),
                len(result),
            )
            result = win32_list

    if not result:
        result = [{"index": 0, "label": "All displays", "width": 0, "height": 0}]

    log.info(
        "Monitors available: %d (%s)",
        len(result),
        ", ".join(m["label"] for m in result),
    )
    return result


def monitors_need_mss_note(monitors: list[dict] | None = None) -> bool:
    """True when per-monitor capture may be limited (mss missing).

    note: the *monitors* argument is currently unused but kept so callers
    can pass their monitor list without caring about the implementation.
    """
    return not MSS_AVAILABLE or mss is None


def normalize_monitor_indices(indices: list[int] | None) -> list[int]:
    """Resolve selection: empty → all displays; if 0 present, only all displays."""
    if not indices:
        return [0]
    cleaned = sorted({int(i) for i in indices if int(i) >= 0})
    if not cleaned:
        return [0]
    if 0 in cleaned:
        return [0]
    return cleaned


def take_step_screenshot(
    session_dir: Path,
    index: int,
    record_steps: list,
    session_log: list,
    monitors: list[int] | None = None,
    on_status: Callable[[str], None] | None = None,
) -> None:
    """Capture the selected monitors and append a step entry.

    Saves one JPEG per selected monitor into *session_dir* and appends a
    single step entry (with all images) to *record_steps*.

    note: *session_log* receives the same entry but is currently write-only
    (never read back); kept to avoid changing the call signature.
    """
    if not MSS_AVAILABLE or not PIL_AVAILABLE or mss is None or Image is None:
        return

    mon_indices = normalize_monitor_indices(monitors)
    timestamp = datetime.now().strftime("%Y-%m-%d_%H-%M-%S")
    images: list[dict] = []

    try:
        with mss.mss() as sct:
            available = len(sct.monitors)
            for mon_idx in mon_indices:
                if mon_idx < 0 or mon_idx >= available:
                    log.warning(
                        "Monitor index %s out of range (0..%s)",
                        mon_idx,
                        available - 1,
                    )
                    continue
                if mon_idx == 0 and len(mon_indices) == 1:
                    img_name = f"{timestamp}_step_{index}.jpg"
                    mon_label = "All displays"
                else:
                    img_name = f"{timestamp}_step_{index}_m{mon_idx}.jpg"
                    mon_label = (
                        "All displays" if mon_idx == 0 else f"Monitor {mon_idx}"
                    )

                path = session_dir / img_name
                sct_img = sct.grab(sct.monitors[mon_idx])
                img = Image.frombytes("RGB", sct_img.size, sct_img.bgra, "raw", "BGRX")
                img.save(path, "JPEG", quality=60)
                images.append(
                    {
                        "image": str(path),
                        "rel_image": img_name,
                        "monitor": mon_idx,
                        "label": mon_label,
                    }
                )
    except Exception as e:
        log.warning("Screenshot failed: %s", e)
        return

    if not images:
        return

    entry = {
        "index": index,
        "images": images,
        "image": images[0]["image"],
        "rel_image": images[0]["rel_image"],
        "time": datetime.now().strftime("%H:%M:%S"),
    }
    record_steps.append(entry)
    session_log.append(entry)
    if on_status:
        labels = ", ".join(img["label"] for img in images)
        on_status(f"SNAP #{index} ({labels})")


def generate_html_report(
    session_dir: Path,
    record_steps: list,
    colors: dict,
) -> Path | None:
    """Write Step_Report.html into *session_dir* from the recorded steps.

    Returns the report path, or None when there are no steps to report.
    """
    if not record_steps:
        return None
    report_path = session_dir / "Step_Report.html"
    c = colors
    style = (
        f"body{{background:{c['bg_deep']};color:{c['text_main']};"
        f"font-family:'Segoe UI',sans-serif;padding:20px}}"
        f".step{{background:{c['bg_glass']};border:1px solid {c['border_neon']};"
        f"border-radius:12px;padding:15px;margin-bottom:20px;"
        f"box-shadow:0 4px 15px rgba(0,0,0,.3)}}"
        f".meta{{color:{c['cyan_neon']};font-family:'Consolas',monospace;"
        f"font-size:14px;margin-bottom:10px;font-weight:bold}}"
        f".mon{{color:{c['orange_neon']};font-size:12px;margin:8px 0 4px}}"
        f"img{{max-width:100%;border-radius:8px;border:1px solid {c['border_neon']};"
        f"margin-bottom:8px}}"
        f"h1{{color:{c['cyan_neon']};border-bottom:2px solid {c['cyan_neon']};"
        f"padding-bottom:10px}}"
        f".error{{color:{c['danger_neon']};font-weight:bold}}"
    )
    steps_html = ""
    for s in record_steps:
        imgs = s.get("images")
        if not imgs:
            imgs = [
                {
                    "image": s.get("image", ""),
                    "rel_image": s.get("rel_image", ""),
                    "label": "",
                }
            ]
        img_blocks = ""
        for im in imgs:
            label = im.get("label") or ""
            label_html = f'<div class="mon">{label}</div>' if label else ""
            if os.path.exists(im.get("image", "")):
                img_blocks += f'{label_html}<img src="{im["rel_image"]}">'
            else:
                img_blocks += (
                    f'{label_html}<p class="error">IMAGE DELETED: '
                    f'{im.get("rel_image", "?")}</p>'
                )
        steps_html += (
            f'<div class="step">'
            f'<div class="meta">STEP #{s["index"]} | TIME: {s["time"]}</div>'
            f"{img_blocks}</div>\n"
        )
    html = (
        "<!DOCTYPE html><html>"
        f"<head><meta charset='utf-8'>"
        f"<title>Pro Cliccare - Step Report</title>"
        f"<style>{style}</style></head>"
        f"<body><h1>STEP RECORDING REPORT</h1>"
        f"<p>Session: {datetime.now().strftime('%Y/%m/%d %H:%M:%S')}</p>"
        f"<p>Created by Apofisy with Cursor</p>"
        f"{steps_html}</body></html>"
    )
    with open(report_path, "w", encoding="utf-8") as f:
        f.write(html)
    return report_path
