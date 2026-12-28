# Omacam

> Minimalist native webcam photo app built for [Omarchy](https://omarchy.org/).

[![Platform](https://img.shields.io/badge/platform-Omarchy%20%2F%20Arch%20Linux-1793D1?style=flat-square)](#requirements)
[![Stack](https://img.shields.io/badge/stack-C%2B%2B17%20%2B%20Qt%206%20Quick-41CD52?style=flat-square)](#project-structure)
[![License](https://img.shields.io/badge/license-MIT-blue?style=flat-square)](LICENSE)

Omacam does one job well: open instantly, show a clean live viewfinder, take a lossless PNG photo from the keyboard, and stay completely native to your Omarchy desktop—following your active theme, Hyprland corner rounding, and display language live.

## Features

- **Instant startup** — Defers `VideoOutput` / Qt Multimedia probing until after the window is shown so launch stays snappy.
- **Keyboard-first workflow** — Capture, cycle timer, mirror, switch cameras, and copy to clipboard without touching the mouse.
- **Countdown timer** — Instant shutter or 3s / 5s / 10s countdown with `Esc` cancel and visual shutter flash.
- **Mirror & multi-camera support** — Live horizontal mirror toggle and instant cycling across connected webcams.
- **Atomic lossless saves** — Writes PNG photos atomically via `QSaveFile` to `~/Pictures` (falls back cleanly if needed).
- **Clipboard integration** — One-key copy (`Ctrl+C`) of the last photo or optional auto-copy on every shot.
- **Live Omarchy integration** — Tracks `~/.local/state/omarchy/current/theme/colors.toml`, Hyprland `decoration:rounding` via IPC socket events (no polling), and `~/.config/omarchy/language` (`en`, `pt-BR`, `da`, `ar` with RTL layout mirroring).

## Shortcuts

| Key | Action |
| --- | --- |
| `Space` / `Enter` | Take photo (or trigger active countdown) |
| `Esc` | Cancel countdown / close shortcuts overlay |
| `T` | Cycle timer (`Off` → `3s` → `5s` → `10s`) |
| `M` | Toggle horizontal mirror |
| `C` | Switch to next camera |
| `Ctrl+C` | Copy last captured photo to clipboard |
| `A` | Toggle auto-copy to clipboard |
| `?` | Show or hide the shortcuts overlay |
| `Q` | Quit |

## Requirements

On Omarchy / Arch Linux:

```bash
omarchy pkg add base-devel cmake qt6-base qt6-declarative qt6-multimedia qt6-svg qt6-wayland
```

## Build & Install

Clone the repository, build, and run the offscreen test suite:

```bash
git clone https://github.com/maaure/omacam.git
cd omacam
./bin/build
./bin/test
```

Install into your local user prefix so Omacam appears in the Omarchy app launcher (`Super+Space`):

```bash
cmake --install build --prefix ~/.local
```

To uninstall a local install:

```bash
xargs rm < build/install_manifest.txt
```

## Optional Hyprland Keybinding

Add a binding in `~/.config/hypr/bindings.lua` if you want a global shortcut:

```lua
o.bind("SUPER + SHIFT + C", "Omacam", { launch = "omacam", focus = "^omacam$" })
```

Then reload Hyprland:

```bash
hyprctl reload && hyprctl configerrors
```

## Project Structure

```text
├── CMakeLists.txt           # Core static library, binary, tests, and install rules
├── bin/
│   ├── build                # Release CMake build helper
│   └── test                 # Offscreen Qt Test runner (ctest)
├── src/
│   ├── main.cpp             # Application entry point and QML wiring
│   ├── backend.{h,cpp}      # Camera devices, shutter, timer, atomic save, clipboard
│   ├── theme.{h,cpp}        # Live Omarchy colors.toml and Hyprland rounding watcher
│   ├── translator.{h,cpp}   # Live Omarchy language & RTL layout manager
│   ├── Main.qml             # Viewfinder, bottom bar, toasts, and shortcuts overlay
│   ├── Viewfinder.qml       # Deferred Qt Multimedia VideoOutput loader
│   ├── resources.qrc        # Embedded QML, SVG icon, and translation catalogs
│   └── i18n/                # Translation catalogs (en, pt-BR, da, ar)
├── share/
│   ├── omacam.desktop       # Desktop entry with localized comments
│   └── omacam.svg           # Application icon
└── tests/
    └── omacam_tests.cpp     # Offscreen backend, theme, i18n, and real-window UI tests
```

## Development

Run verbose tests offscreen (no hardware camera or display required):

```bash
./bin/test -V
```

Lint QML files:

```bash
/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml
```

## License

[MIT](LICENSE)
