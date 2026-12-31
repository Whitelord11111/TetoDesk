# Teto Desk

**What's new in 2.4.1:** crisp native **`128×128` HiDPI Win32 dock icons** (zero Explorer gray frames, `HighQualityBicubic` rendering), a **resizable Dock (`70–150%`)** with a **custom icon-rich Overflow HUD (`...`)**, **adjustable music visualizer overlays** (size, opacity & desktop positioning over live wallpapers), an **animated Calendar day drawer** (up to 8 notes per date), **one-click note copy & smooth full expansion**, a **custom desktop right-click menu**, clean wallpapers without overlays on fresh installs (preserving 100% of existing profiles on upgrade), 1-click autostart migration across copies, Studio ClearType, and SHA-256 verified auto-updates. [Full Changelog 2.4.0 → 2.4.1](CHANGELOG.md)

<p align="center">
  <a href="README.md">Русский</a> · <strong>English</strong>
</p>

<p align="center">
  <a href="https://github.com/Whitelord11111/TetoDesk/releases/latest">
    <img src="https://img.shields.io/badge/DOWNLOAD_TetoDesk.exe-v2.4.1_(Windows_10_%2F_11_x64)-E53953?style=for-the-badge" alt="Download Teto Desk (Releases)" height="46" />
  </a>
</p>

<h2 align="center">
  <a href="https://github.com/Whitelord11111/TetoDesk/releases/latest">⬇️ DOWNLOAD TETO DESK — RELEASES PAGE ⬇️</a>
</h2>

> **Zig is NOT required!** Click the button above, download **`TetoDesk.exe`** (or `TetoDesk-2.4.1-win64.zip`), and run it. No installer and no administrator privileges needed — Zig is *only* required if you want to build from source. If Windows SmartScreen warns about an unsigned executable, click **More info → Run anyway**.

A portable desktop customization studio for **Windows 10 and Windows 11 (x64)** styled around Kasane Teto. Written in pure native C++17 (Win32 / Direct3D 11 / DirectComposition / Media Foundation / WIC / WASAPI) — a single standalone executable with zero Electron, zero WebView2, no installer, and no admin rights required.

![Teto Desk 2.4.1 — desktop with Floating Dynamic Island, Adaptive Dock, Calendar, Tasks, and Widgets](docs/images/desktop.png)

## Features

- **6 Built-in Live 1080p Scenes + Unlimited "My Wallpapers" Library + Adjustable Music Overlays** — 6 built-in 1080p MP4 live scenes (*Protocol 04*, *Scarlet Horizon*, *Night Signal*, *Machine Love*, *Teto Thinking*, *Muse Dash*) plus 7 customizable overlay effects with an independent animation toggle. Fresh installs start with clean live wallpapers (no effects on top), while upgrades from earlier versions preserve 100% of user settings.
  - **Custom Music Overlays over Wallpapers:** adjust **size (`15–100%`)**, **opacity (`0–100%`)**, and **position** (3×3 alignment grid, Studio drag, or live desktop placement) per visualizer scene — applied right over your active wallpaper without overwriting it.
  - **Unlimited Personal Library (`wallpapers.v1.txt`):** multi-file import via the native Windows file picker (`IFileOpenDialog`) and multi-file drag-and-drop (`.mp4`, `.mov`, `.wmv`, `.m4v`, `.gif`, `.png`, `.jpg`, `.webp`, `.bmp`, plus `.mkv`, `.webm`, `.avi`, `.flv`, `.ts`, `.ogv` via low-priority `BELOW_NORMAL` background `ffmpeg` transcoding cache), paginated 8-card gallery with background thumbnail generation, independent Studio preview without overwriting your live desktop wallpaper, filename search in `Ctrl + K`, and safe removal from the library without ever deleting original files from disk.
  - **Wallpaper Engine / External Wallpaper Pass-Through:** disables Teto Desk's wallpaper layer while keeping all widgets, Dynamic Island, Dock, and System Tray floating cleanly on top of Wallpaper Engine's live 3D/web scenes (with a quick Steam Workshop folder picker).
- **Light & Dark Themes, Full Russian / English UI, Studio ClearType & Multi-Monitor Picker** — instant switching between Light and Dark studio/panel themes, subpixel **ClearType** text rendering in Studio (crisp typography including 21:9 `2560×1080`), complete Russian and English localization, a **custom Teto Desk right-click menu** on empty desktop space and widgets, and display pinning with mixed-DPI scaling and automatic fallback when a monitor disconnects.
- **60fps Animated Volume Mixer & Network Quick Panels (`QuickPanel`)** — smooth slide/fade/morph animations anchored directly above the Dock (or below the top bar):
  - **Per-App Volume Mixer:** master and per-application WASAPI volume control (sessions grouped by process), per-channel mute (plus middle-click on the Dock speaker icon for instant master mute), and **per-app volume memory** (`mixer.ini`) with one-click level recall.
  - **Network Panel:** live connectivity status via Windows Network List Manager, active network list, and quick shortcuts to **Wi-Fi** and **Network settings**.
- **Command & Wallpaper Palette (`Ctrl + K`), Safe Mode (`--safe`) & Restore Dock** — keyboard-first search across all settings, actions, and files in your personal wallpaper library (in both English and Russian). **Restore Dock** in Studio and the tray brings the Dock back without resetting shortcuts; **Safe Mode (`--safe`)** (manual flag or automatic trigger after two interrupted startups via `boot-health.ini`) opens Studio safely without taking over the taskbar or starting video decoders.
- **Adaptive Smart Dock, Hover Window Switcher, Layout Switcher & Custom System Tray** — shows pinned shortcuts alongside all open Windows apps, hides the native taskbar with guaranteed restoration on exit, and morphs into a full-width **bottom bar** whenever a window is maximized.
  - **Clickable Keyboard Layout Switcher (`EN` / `RU`)** in the bottom Dock bar and top-right bar — switches the active window's input layout in one click with a Dynamic Island OSD indicator.
  - **Hover Window Switcher HUD (`WinPeek`):** multi-window indicator dots under icons with `2+` windows; hovering opens a compact HUD with window count, window list (supporting groups of `20+` windows), click-to-focus, reliable close (`×`), launch new instance (`+`), and quick pin/unpin.
  - **Smooth 60fps Drag-to-Reorder:** drag pinned or open apps horizontally to reorder with spring physics, drag an open app into the pinned zone to pin it at the exact slot, and adjust per-app volume with `Alt + Mouse Wheel`.
  - **Resizable Dock (`70–150%`), Crisp `128×128` HiDPI Icons & Custom Overflow HUD (`...`):** native `128×128` Win32 `.exe`/`.lnk` icon extraction via `PrivateExtractIconsW` (zero Explorer gray jumbo frames) rendered with `HighQualityBicubic`; dedicated **Dock size** slider (`70–150%`, `85% / 100% / 120%` presets, plus `Ctrl + Wheel` over the Dock) with live capacity recalculation; clicking `...` opens a custom scrollable HUD showing real app icons, window counts, hover close (`×`), click-to-focus, middle-click new window, and right-click app menu.
  - **Custom Smoked-Obsidian System Tray & Right-Click HUD:** **Left-click `^`** opens Teto Desk's custom System Tray flyout; **Right-click any tray icon** opens a dedicated context menu strictly above the flyout (*Open app*, *App menu (Win)*, *Close app*, *End task* with confirmation and protection for critical Windows system processes); **Right-click `^`** opens the native Windows overflow menu.
- **Dynamic Island 2.0 (Notch & Floating Styles) + Universal Audio Capture** — switch between the top-bezel **Notch** and **Floating** pill styles; controls any Windows SMTC media player plus automatic **WASAPI audio fallback** (captures AIMP even minimized to tray, foobar2000, VLC, Winamp, mpv, custom players, and any audio-emitting app), synced **Live Lyrics** (`lrclib.net`), favorites & track timeline bookmarks, system OSD popups (volume, keyboard layout, clipboard, focus), and a RAM-only **clipboard history** tab (last 8 snippets).
- **Magnetic 12 px Widget Grid, Calendar Notes & Daily Tasks** — 10 desktop widgets (Clock, Now Playing, cleaned 6-tab Audio Visualizer & Tape Deck, System Telemetry, Weather, World Clocks, Calendar, Snow Globe with independent timer, Focus Timer with lock/idle auto-pause, and Tasks).
  - **Magnetic Widget Grid (12 px):** snaps real card edges and centers to neighboring widgets, preserves alignment while resizing with `Ctrl + Wheel`, temporarily bypasses snapping with `Alt`, and includes a one-click **Align** action in Studio.
  - **Calendar & Tasks:** month navigation, **animated Calendar day drawer** (up to **8 notes per date** in `agenda.ini` with multi-dot indicators, add, edit, 1-click copy, full expand, and 1-click delete), one-off and **daily recurring tasks** (up to 320 chars, auto-resetting each local day), **one-click copy** with animated checkmark confirmation, **smooth full-note expand/collapse** right inside the widget with full multi-line word wrapping, and a crisp DPI-aware input dialog.
- **SHA-256 Verified GitHub Auto-Updater, 1-Click Startup Migration, 11 WASAPI Visualizers, Login/Restart Screens & Zen Mode (`Win + Alt + Z`)** — silent GitHub Release checks with strict HTTPS/host allowlist, size, `AMD64` PE header, and `SHA256SUMS.txt` verification before auto-restart, 1-click startup migration when upgrading from another copy/folder of `TetoDesk.exe`, 11 procedural audio visualizers (including 3D Saturn in fullscreen `F11`), and customizable welcome/restart screens with `Esc` cancel.
- **Windows 10/11 Compatibility, Efficiency & NVIDIA Instant Replay Safe** — universal x86-64 binary (`-mcpu=x86_64`, dynamic `MFPlat.DLL` loading for Windows N/LTSC editions), Media Foundation low-latency mode (`MF_LOW_LATENCY`), automatic memory release when Studio is minimized, fullscreen game auto-pause, and full **NVIDIA Instant Replay / ShadowPlay** & OBS compatibility (`WDA_NONE` on every window). Single portable `.exe` (~87 MB including all 6 embedded 1080p MP4 scenes).

## Screenshots

### Teto Desk 2.4.1 Studio (Dark & Light Themes) & Unlimited "My Wallpapers" Library

![Teto Desk 2.4.1 Studio home screen (Dark theme)](docs/images/en/studio-home.png)

![Teto Desk 2.4.1 Studio home screen (Light theme)](docs/images/en/studio-light.png)

![Live Wallpapers — 6 built-in scenes & unlimited My Wallpapers library](docs/images/en/studio-wallpapers.png)

### Volume Mixer, Network Panel & Command Palette (`Ctrl + K`)

![Per-App Volume Mixer with level memory](docs/images/en/quick-mixer.png)

![Network and Internet quick panel](docs/images/en/quick-network.png)

![Command & Wallpaper Search Palette (Ctrl+K)](docs/images/en/search-palette.png)

### Adaptive Bottom Bar, Visualizer Widget, Window Switcher & System Tray

![Adaptive Bottom Bar Teto Desk 2.4.1](docs/images/dock-bar.png)

![Cleaned Audio Visualizer & Tape Widget Teto Desk 2.4.1](docs/images/widget-visualizer.png)

![Hover Window Switcher HUD](docs/images/win-peek.png)

![Custom System Tray Flyout HUD](docs/images/system-tray.png)

![Custom Tray Right-Click Context HUD](docs/images/tray-ctx.png)

![Dynamic Island 2.0](docs/images/island.png)

![Fullscreen 3D Saturn WASAPI Audio Visualizer](docs/images/visualizer-saturn.png)

## Quick Start

1. Download **`TetoDesk.exe`** or `TetoDesk-2.4.1-win64.zip` from the [Releases](https://github.com/Whitelord11111/TetoDesk/releases/latest) page (extract the ZIP anywhere if you chose the archive).
2. Run `TetoDesk.exe` — no installer, no Zig, and no admin privileges required. If Windows SmartScreen appears, click **More info → Run anyway**.
3. Open Studio anytime via `Win + Alt + T`, the `||.` Dock button, or the system tray icon. Switch the UI language between **RU** and **EN** using the language button in the bottom-left sidebar (or top bar on Home). To launch without taking over the desktop or taskbar, run `TetoDesk.exe --safe`.

Closing Studio with `×` minimizes it to the background. To exit completely and automatically restore the Windows taskbar, choose **Quit** in Studio or **Exit Teto Desk** from the tray icon.

## Shortcuts & Controls

| Action | Control |
|---|---|
| Toggle Studio window | `Win + Alt + T`, `||.` Dock button, or tray icon |
| Command, Settings & Wallpaper Palette | `Ctrl + K` (inside Studio) |
| Zen Mode (hide / restore widgets) | `Win + Alt + Z` |
| Volume Mixer / Network panel | Click volume `%` or globe icon in Dock / top bar |
| Mute / unmute master volume | Middle-click speaker icon in Dock or click speaker in bar |
| Switch keyboard layout (`EN` / `RU`) | Click `EN` / `RU` pill in bottom Dock bar or top bar |
| Teto Desk Tray / native Windows tray | `Left-click` / `Right-click` on `^` in Dock or bottom bar |
| Custom tray app menu (open / close / end task) | `Right-click` any app icon inside the Tray flyout |
| Switch to or close a specific app window | Hover over an app icon in the Dock (Window Switcher HUD) |
| Reorder apps or pin a running app | Drag icon left/right inside the Dock |
| Move widget (snapped / free) | Drag widget (`Alt` temporarily disables the 12 px magnetic grid) |
| Resize widget or Dock (`70–150%`) | `Ctrl + Mouse Wheel` over a widget or the Dock (or use the Dock size slider) |
| Custom Dock Overflow HUD | Click `...` in the Dock (`Left-click` open, `Middle-click` new window, `Right-click` menu) |
| Teto Desk desktop context menu | `Right-click` on empty desktop space or any widget |
| Slide Dynamic Island horizontally | Drag Island background (locked to the top edge) |
| Per-app volume | `Alt + Mouse Wheel` over an app icon in the Dock |
| Launch a new window for an app | `Shift + Left-click` or `Middle-click` in the Dock |
| Pin / unpin / close app | `Right-click` an app icon in the Dock |
| Add / remove track timeline bookmark | `Right-click` on the Island progress wave |
| Fullscreen audio visualizer (from Studio) | `F11` (`Space` pause, `←` `→` scenes, `Esc` exit) |
| Cancel restart countdown | `Esc` |

## Requirements & Building from Source

**Runtime:** Windows 10 x64 (1903–22H2) or Windows 11 x64 (21H2–26H2). Background transcoding of `.mkv`/`.webm`/`.avi` optionally uses `ffmpeg` (auto-detected in `PATH`, next to `TetoDesk.exe`, `C:\ffmpeg`, WinGet, Scoop, or Chocolatey).  
**Build from source:** [Zig 0.17.0](https://ziglang.org/download/) in `PATH` (compiles the single translation unit `Main.cpp` + `resources.rc` via `zig c++ -std=c++17` and `zig rc`, no Visual Studio needed).

```powershell
git clone https://github.com/Whitelord11111/TetoDesk.git
cd TetoDesk
.\Build.ps1
```

Build and run the isolated offline QA suite (writes screenshots and logs to `..\QA` without touching your desktop or settings):

```powershell
.\Build.ps1 -TestBuild -Out TetoDesk.test.exe
.\TetoDesk.test.exe --offline
.\TetoDesk.test.exe --probe-panels
```

## Privacy & Local Data

- **Local-only storage:** settings (`studio.ini`), wallpaper library path list (`wallpapers.v1.txt`), calendar notes (`agenda.ini`), per-app volume memory (`mixer.ini`), safe-boot counter (`boot-health.ini`), favorite tracks (`favorites.tsv`), track bookmarks (`bookmarks.tsv`), optional Spotify config (`spotify.ini`), and transcoded video cache (`VideoCache\`) are stored strictly locally in `%LOCALAPPDATA%\TetoDesk`. Original user wallpapers are never copied or deleted from disk when removed from the library.
- **Clipboard history:** up to 8 recent text snippets are held strictly in RAM and cleared on exit — never written to disk or sent over the network.
- **Optional network requests (only when enabled):**
  - *Live Lyrics* — sends track title, artist, and duration to the public keyless `lrclib.net` API (toggleable in Music or Island).
  - *Weather* — queries `open-meteo.com` only if you enter a city.
  - *Auto-Updater* — checks latest release metadata from `api.github.com` (can be permanently muted with "Do Not Disturb" or in Settings).
  - *Spotify (optional)* — OAuth PKCE refresh token is encrypted via Windows DPAPI (`CryptProtectData`) bound to your Windows user account.
- **Zero telemetry:** no analytics, no tracking, and no silent background reporting.

## Credits & License

- **Kasane Teto** — non-commercial fan project; character rights belong to [TwinDrill](https://kasaneteto.jp/).
- Neutral Graphite design tokens and easing curve adapted from [unslop](https://heydamir.design/unslop) (Damir Sokolovsky / `@heydamir`, CC BY 4.0).
- Source code is licensed under the [MIT License](LICENSE).
