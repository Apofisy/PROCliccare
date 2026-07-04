"""File logging and crash capture."""

from __future__ import annotations

import faulthandler
import logging
import sys
import threading
import traceback
from datetime import datetime
from pathlib import Path

from pro_cliccare.config import resolve_config_paths

_LOG_PATH: Path | None = None
# Keep the native-crash file handle alive for the process lifetime;
# faulthandler writes to its raw fd when the interpreter crashes.
_FAULT_FILE = None


def get_log_path() -> Path | None:
    return _LOG_PATH


def setup_logging() -> Path:
    """Configure file logging under the active config directory."""
    global _LOG_PATH, _FAULT_FILE
    config_dir, _ = resolve_config_paths()
    config_dir.mkdir(parents=True, exist_ok=True)
    log_path = config_dir / "pro_cliccare.log"
    crash_path = config_dir / "crash.log"
    native_crash_path = config_dir / "crash_native.log"
    _LOG_PATH = log_path

    # faulthandler catches hard crashes (access violations inside Tcl/Tk,
    # user32, drivers...) that Python exception hooks never see. It dumps
    # the stack of every thread at the moment the process dies.
    try:
        _FAULT_FILE = open(native_crash_path, "a", encoding="utf-8", buffering=1)
        _FAULT_FILE.write(f"\n=== session started {datetime.now():%Y-%m-%d %H:%M:%S} ===\n")
        _FAULT_FILE.flush()
        faulthandler.enable(file=_FAULT_FILE, all_threads=True)
    except OSError:
        _FAULT_FILE = None

    root = logging.getLogger()
    root.handlers.clear()
    root.setLevel(logging.DEBUG)

    fh = logging.FileHandler(log_path, encoding="utf-8")
    fh.setLevel(logging.DEBUG)
    fh.setFormatter(
        logging.Formatter("%(asctime)s [%(levelname)s] %(name)s: %(message)s")
    )
    root.addHandler(fh)

    log = logging.getLogger("pro_cliccare")

    def _excepthook(exc_type, exc, tb):
        log.critical("Unhandled exception", exc_info=(exc_type, exc, tb))
        try:
            with open(crash_path, "a", encoding="utf-8") as f:
                f.write(f"\n--- unhandled exception {datetime.now():%Y-%m-%d %H:%M:%S} ---\n")
                traceback.print_exception(exc_type, exc, tb, file=f)
        except OSError:
            pass
        # stderr may be missing in a windowed (no-console) exe
        try:
            sys.__excepthook__(exc_type, exc, tb)
        except Exception:
            pass

    sys.excepthook = _excepthook

    if hasattr(threading, "excepthook"):

        def _thread_hook(args):
            log.critical(
                "Thread exception in %s",
                getattr(args.thread, "name", args.thread),
                exc_info=(args.exc_type, args.exc_value, args.exc_traceback),
            )
            try:
                with open(crash_path, "a", encoding="utf-8") as f:
                    f.write("\n--- thread exception ---\n")
                    traceback.print_exception(
                        args.exc_type,
                        args.exc_value,
                        args.exc_traceback,
                        file=f,
                    )
            except OSError:
                pass

        threading.excepthook = _thread_hook

    log.info("Logging started → %s", log_path)
    log.info("Crash log → %s", crash_path)
    log.info("Native crash log → %s", native_crash_path)
    return log_path

