# PRO CLICCARE v1.1

Lightweight Windows click automation with pin recording, human-like delays, optional smooth cursor movement, multi-monitor screenshots, and HTML session reports.

**Created by Apofisy with Cursor**

## Quick start

### Download (recommended)

1. Open the repository **Releases** tab on GitHub and download `ProCliccare-Portable.exe`.
2. Place it in any folder (USB drive, Desktop, etc.).
3. Run it. On first launch, settings are saved in a `data/` folder next to the exe.

### Run from source

- Windows 10/11
- Python 3.10+

```bash
pip install -r requirements.txt
python main.py
```

Runtime dependencies: `Pillow`, `pystray`, `mss` (all listed in `requirements.txt`).

## Features

- Record **pins** (screen click targets) with left/right button and 0–2 clicks
- **Export / import** pin profiles as JSON
- Configurable min/max delay, rounds (`0` = infinite), jitter, random order
- **Smooth move** — gradual cursor travel instead of teleport
- Auto screenshots for **click pins only** (`clicks` 1 or 2), with **single or multi-monitor** selection
- HTML step reports + in-app session explorer (LOG button)
- Global hotkeys, system tray, compact mode, light/dark themes
- Optional **hide from capture** (display affinity)
- **Portable** — single `.exe`; config and logs live beside the app in `data/`

Settings and system options (hotkeys, transparency, theme) are in the **EXTRA** panel (footer button).

## Hotkeys (defaults)

| Action | Shortcut |
|--------|----------|
| Start | `Ctrl+Alt+S` |
| Stop | `Ctrl+Alt+Q` |
| Hide to tray | `Ctrl+Alt+T` |
| Exit | `Ctrl+Alt+E` |

Hotkeys are rebindable in **EXTRA → SYSTEM HOTKEYS**.

## Pin profiles

Export/import uses JSON:

```json
{
  "format": "pro_cliccare_pins",
  "version": 1,
  "pins": [
    {"x": 100, "y": 200, "button": "left", "clicks": 1}
  ]
}
```

Pins with `clicks: 0` move the cursor only (no click). They are **not** included in auto-screenshot sessions.

## Configuration

| Mode | Config location |
|------|-----------------|
| Portable `.exe` (release build) | `<folder-of-exe>/data/config.json` |
| Source + `portable.flag` or `PRO_CLICCARE_PORTABLE=1` | `<project>/data/config.json` |
| Source (default, no portable flag) | `%LOCALAPPDATA%\ProCliccare\config.json` |

Older configs under `%TEMP%\ProCliccare` are read once and migrated. Legacy `nodes` keys are loaded as `pins`.

### Logs

| Mode | Log files |
|------|-----------|
| Portable | `<app>/data/pro_cliccare.log`, `crash.log` |
| Installed / source | `%LOCALAPPDATA%\ProCliccare\pro_cliccare.log`, `crash.log` |

`pro_cliccare.log` records normal events (including DPI changes). `crash.log` is appended on unhandled exceptions.

## Project layout

```
main.py                 Entry point
pro_cliccare/           Application package (UI, automation, Win32)
scripts/build_portable.ps1   Build the single-file portable exe
pro_cliccare_onefile.spec    PyInstaller spec for portable build
requirements.txt        Runtime dependencies
requirements-build.txt  PyInstaller (build only)
```

## Build portable exe

```bash
pip install -r requirements-build.txt
```

```powershell
.\scripts\build_portable.ps1
```

Output: `dist/ProCliccare-Portable.exe` — copy this one file anywhere; config appears in `./data/` on first run.

The build uses `upx=False` in the spec to reduce antivirus false positives.

## Why portable only (no installer)?

For a small personal automation tool, a **single portable exe** is enough: no admin rights, no registry, easy to delete, and settings stay in one folder. That also avoids installer-style behaviors that some antivirus products flag more aggressively.

An installer is mainly useful if you want Start Menu shortcuts, Add/Remove Programs, or corporate deployment — none of which are required here. Releases ship the portable build only.

## Security note

This is a personal automation utility. It simulates mouse input and can optionally hide its window from screen capture. It is **not** malware, a keylogger, or remote-access software.

Unsigned PyInstaller builds may trigger Windows SmartScreen or antivirus heuristics (especially with mouse automation). If that happens:

- Prefer running from source, or
- Build locally with `scripts/build_portable.ps1`, or
- Sign releases with an Authenticode certificate for wider distribution.

There is **no** start-with-Windows / autostart feature (removed to reduce false positives). Older versions may leave a one-time cleanup of legacy startup entries on first launch.

## License

MIT License — see [LICENSE](LICENSE).
