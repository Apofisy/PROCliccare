"""Click-loop automation with UI-thread settings snapshot."""

from __future__ import annotations

import random
import threading
from dataclasses import dataclass, field
from typing import Callable

from pro_cliccare.win32.mouse import send_mouse_click


@dataclass
class ClickSnapshot:
    """Immutable settings captured on the UI thread before the worker starts."""

    min_delay: float
    max_delay: float
    rounds: int  # 0 = infinite
    jitter_enabled: bool
    jitter_pixels: int
    random_order: bool
    screenshot_enabled: bool
    smooth_move: bool = False
    screenshot_monitors: list[int] = field(default_factory=lambda: [0])
    pins: list[dict] = field(default_factory=list)


def parse_snapshot(
    min_s: str,
    max_s: str,
    rounds_s: str,
    jitter_en: bool,
    jitter_px_s: str,
    random_order: bool,
    screenshot_enabled: bool,
    pins: list[dict],
    screenshot_monitors: list[int] | None = None,
    smooth_move: bool = False,
) -> tuple[ClickSnapshot | None, str | None]:
    """Parse UI strings into a snapshot. Returns (snapshot, error_message)."""
    try:
        min_d = float(min_s)
        max_d = float(max_s)
    except ValueError:
        return None, "Min/Max Delay must be numbers."

    if min_d > max_d:
        return None, "Min Delay must be less than or equal to Max Delay."

    try:
        rounds = int(rounds_s)
    except ValueError:
        rounds = 0

    try:
        jitter_px = int(jitter_px_s)
    except ValueError:
        jitter_px = 0

    return (
        ClickSnapshot(
            min_delay=min_d,
            max_delay=max_d,
            rounds=rounds,
            jitter_enabled=jitter_en,
            jitter_pixels=jitter_px,
            random_order=random_order,
            screenshot_enabled=screenshot_enabled,
            smooth_move=smooth_move,
            screenshot_monitors=list(screenshot_monitors or [0]),
            pins=[dict(p) for p in pins],
        ),
        None,
    )


class ClickerEngine:
    """Background click loop. Uses only the snapshot and a running flag."""

    def __init__(
        self,
        is_running: Callable[[], bool],
        on_finished: Callable[[], None],
        on_screenshot: Callable[[int, list[int]], None] | None = None,
        schedule: Callable[[Callable], None] | None = None,
    ):
        self._is_running = is_running
        self._on_finished = on_finished
        self._on_screenshot = on_screenshot
        self._schedule = schedule or (lambda fn: fn())
        self._thread: threading.Thread | None = None
        self._stop_event: threading.Event | None = None

    def start(self, snapshot: ClickSnapshot) -> None:
        """Launch the click loop in a daemon thread using *snapshot*."""
        stop_event = threading.Event()
        self._stop_event = stop_event
        self._thread = threading.Thread(
            target=self._click_loop, args=(snapshot, stop_event), daemon=True
        )
        self._thread.start()

    def stop(self) -> None:
        """Wake and stop the current automation worker."""
        if self._stop_event is not None:
            self._stop_event.set()

    def _click_loop(
        self, snap: ClickSnapshot, stop_event: threading.Event
    ) -> None:
        rounds_done = 0
        step_index = 0

        while self._is_running() and not stop_event.is_set():
            pins = list(snap.pins)
            if snap.random_order:
                random.shuffle(pins)

            for p in pins:
                if not self._is_running() or stop_event.is_set():
                    break
                delay = random.uniform(snap.min_delay, snap.max_delay)
                interrupted = stop_event.wait(delay)
                if interrupted or not self._is_running():
                    break

                x, y = p["x"], p["y"]
                if snap.jitter_enabled:
                    j = snap.jitter_pixels
                    x += random.randint(-j, j)
                    y += random.randint(-j, j)

                clicks = p.get("clicks", 0)
                # Screenshot is taken just BEFORE the click, and only for
                # pins that actually click (clicks >= 1). Move-only pins
                # (clicks == 0) are intentionally not captured.
                if snap.screenshot_enabled and clicks > 0 and self._on_screenshot:
                    if stop_event.wait(0.5) or not self._is_running():
                        break
                    step_index += 1
                    self._on_screenshot(step_index, snap.screenshot_monitors)

                if stop_event.is_set() or not self._is_running():
                    break
                send_mouse_click(
                    x, y, p.get("button", "left"), clicks, smooth=snap.smooth_move
                )

            if not self._is_running():
                break
            rounds_done += 1
            if snap.rounds > 0 and rounds_done >= snap.rounds:
                break

        self._schedule(self._on_finished)
