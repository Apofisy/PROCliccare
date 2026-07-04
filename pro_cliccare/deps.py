"""Optional third-party dependencies."""

from __future__ import annotations

try:
    from PIL import Image, ImageDraw, ImageTk

    PIL_AVAILABLE = True
except ImportError:
    Image = None  # type: ignore[assignment,misc]
    ImageDraw = None  # type: ignore[assignment,misc]
    ImageTk = None  # type: ignore[assignment,misc]
    PIL_AVAILABLE = False

try:
    import pystray

    TRAY_AVAILABLE = True
except ImportError:
    pystray = None  # type: ignore[assignment]
    TRAY_AVAILABLE = False

try:
    import mss

    MSS_AVAILABLE = True
except ImportError:
    mss = None  # type: ignore[assignment]
    MSS_AVAILABLE = False
