<div align="center">

<img src="docs/favicon.png" alt="Pro Cliccare logo" width="96">

# Pro Cliccare

**Click with care.**

**Mouse click automation for Windows. Tiny, fast, free and open source.**

<sub>*Cliccare* is Italian for "to click". Read it as "click care" and you have the idea.</sub>

[**Download**](https://github.com/Apofisy/PROCliccare/releases/latest) &nbsp;·&nbsp; [Website](https://apofisy.github.io/PROCliccare/) &nbsp;·&nbsp; [What's new](CHANGELOG.md)

<img src="docs/screenshots/nodes.png" alt="Pro Cliccare, the NODES tab" width="30%">
<img src="docs/screenshots/engine.png" alt="Pro Cliccare, the ENGINE tab" width="30%">
<img src="docs/screenshots/settings.png" alt="Pro Cliccare, the settings panel" width="30%">

</div>

Record the spots you click, then let Pro Cliccare repeat them with human-like random delays, optional screenshots and an HTML report of every step. One 0.4 MB program, no installer, no Python, no runtime.

## Features

| | |
|---|---|
| 🎯 **Nodes** | Record N points by clicking the screen. Each one has a button (left/right), 0 to 2 clicks (0 = only move), its own X/Y, an extra wait, and can be re-picked or reordered |
| ⏱️ **Engine** | Random delay between a minimum and a maximum, rounds (0 = until stopped), pixel jitter, random order |
| 💾 **Setups** | Keep several named setups and switch between them |
| ⏸️ **Pause and stop** | `Ctrl+Alt+Q` stop, `Ctrl+Alt+P` pause/resume, moving the mouse into a screen corner stops too |
| 📸 **Traces** | Optional screenshot of every clicking step (whole screen, one monitor or one window) with an HTML report and a built-in explorer |
| 🫥 **Stealth capture** | Hide the window from screen capture and screen sharing |
| 🪟 **Tray and hotkeys** | The close button hides it in the tray (right-click the tray icon > Exit to quit), global hotkeys you can rebind |
| 🎨 **Looks** | Dark/light theme, transparency, always on top, compact mode, start with Windows |
| 🧳 **Portable** | One switch keeps settings next to the exe instead of in `%APPDATA%` |

## Screenshots

<p align="center">
  <img src="docs/screenshots/traces.png" alt="The traces explorer with the screenshots of one run" width="70%">
</p>

## How to use

1. **ENGINE:** set the delays, rounds and options.
2. **NODES:** type how many points, press **RECORD** and click the spots on screen (ESC cancels). Click a node in the list to fine-tune it.
3. Press **START**. `Ctrl+Alt+Q` stops at any time.
4. With Auto Screenshots on, press **TRACES** to look at what happened.

Everything is saved the moment you change it, so there is no save button.

## Safety

- Screenshots show whatever is on screen, so they can contain private data. They stay on your PC, in the folder you chose; delete a session from the explorer when you no longer need it.
- Corner stop and `Ctrl+Alt+Q` are there so you are never locked out by a run.
- Pro Cliccare sends ordinary mouse clicks. Some programs and games block or forbid automated input, so check the rules of whatever you automate.

## Where settings live

`%APPDATA%\ProCliccare\config.json` (log: `pro_cliccare.log`). Turn on **PORTABLE DATA** in the settings panel to use a `ProCliccare-Data` folder next to the exe instead. Settings from the older Python version, if present in `%TEMP%\ProCliccare`, are imported on first start.

## Build

Needs Visual Studio 2022 (C++ tools) and CMake.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Output: `build\Release\ProCliccare.exe`.

## Licence

[GPL-3.0](LICENSE)
