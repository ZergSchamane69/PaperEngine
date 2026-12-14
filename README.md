# PaperEngine

![Saturn’s rings stretching across three Windows displays, with a portrait display on the left](docs/screenshots/saturn-desktop.png)

**[Build and start](BUILD-QUICKSTART.md) · [Controls and presets](docs/usage.md) · [Architecture](docs/architecture/README.md)**

## Features

- **One continuous ASCII wallpaper.** Each monitor shows part of the same scene, even across mixed resolutions and orientations. The Saturn image combines three real outputs in their calibrated positions.
- **Interactive Cosmic Explorer.** Scroll to zoom, drag to orbit and double-click to follow an object. Apply the view to your desktop.
- **Astronomical events.** Jump to an eclipse or a planetary event, then scrub through simulation time to see how the alignment changes.

## Inside Cosmic Explorer

| Solar system | Jupiter’s Great Red Spot | Saturn’s rings |
|:---:|:---:|:---:|
| [![Planet orbits in the manager preview](docs/screenshots/solar-system.png)](docs/screenshots/solar-system.png) | [![Jupiter rendered in ASCII](docs/screenshots/jupiter.png)](docs/screenshots/jupiter.png) | [![Saturn in the manager preview](docs/screenshots/saturn.png)](docs/screenshots/saturn.png) |

## Quick Start

On Windows 11 x64, install Visual Studio's Desktop development with C++ workload, the Windows SDK, C++ CMake tools and Python 3 on PATH. Quit any running copy of PaperEngine. From PowerShell in the repository root on an unlocked desktop, build, run the tests and start the wave wallpaper.

```powershell
.\tools\build.cmd
if ($LASTEXITCODE -eq 0) { .\build\windows-release\PaperEngine.exe --config .\paperengine.json }
```

Open `build\windows-release\PaperEngine.Manager.exe` and choose **Explorer** to try Cosmic Explorer. Use **Ctrl+Alt+Space** to interact with the wallpaper and **Esc** to return to your icons. To stop the wallpaper, choose **PaperEngine beenden** in the tray.

See the [build guide](BUILD-QUICKSTART.md) for prerequisites and the [controls guide](docs/usage.md) for navigation and presets.

## Platform Status

- **Windows 11** runs the full app. The interface is in German.
- **Linux (Ubuntu on WSL)** has only been used to build and test the [astronomical clock](BUILD-QUICKSTART.md#headless-time-library).
- **macOS** is untested.

## Project Map

| To follow… | Start here |
| --- | --- |
| A frame from the desktop to the screen | [Runtime and entry point](src/runtime/app.cpp) → [Engine and scene selection](src/engine/animation.cpp) → [Rendering](src/rendering/render.cpp) |
| A Cosmic Explorer interaction | [Manager](src/manager/main.cpp) and [Explorer simulation](src/explorer/solar_explorer.cpp) |
| A change to object details | [Display values](src/manager/scene_readout.hpp) and [readout tests](tests/unit/scene_readout_tests.cpp) |
| A check or data update | [Test index](tests/README.md), [data](data/) and [build and data scripts](tools/) |

[Architecture and source map](docs/architecture/README.md) · [Changelog](CHANGELOG.md)
