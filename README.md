# PaperEngine

PaperEngine draws animated ASCII wallpapers behind the icons on a Windows 11 desktop. A single scene spans the monitors, with one simulation time and a separate output per display. The native C++20 manager previews changes before you apply them.

![Saturn and its rings in the Cosmic Explorer preview](docs/benchmarks/cosmic-explorer/saturn-manager.png)

## Run it from source

Use an unlocked Windows 11 x64 desktop with the [build prerequisites](BUILD-QUICKSTART.md). Close PaperEngine from the tray first. From PowerShell in this directory, build Release, run the tests and open the manager.

```powershell
.\tools\build.cmd
if ($LASTEXITCODE -eq 0) { .\build\windows-release\PaperEngine.Manager.exe }
```

Open **Explorer** to explore the solar system, or choose **Bibliothek** for waves, the torus, particles, planets and clips. **Aktivieren** starts the wallpaper. **Übernehmen** applies edits. Closing the manager leaves the wallpaper running. Use **PaperEngine beenden** in the tray to quit.

For a short standalone preview without activating a wallpaper, close the manager and runtime and run

```powershell
.\build\windows-release\PaperEngine.exe --preview --seconds 5 --config .\examples\torus.json
```

[Build, targeted tests and packaging](BUILD-QUICKSTART.md) · [Controls, clips and configuration](docs/usage.md) · [Changelog](CHANGELOG.md)

## Read the code

| Start here | What to follow |
|---|---|
| [Animation](src/animation.cpp) | Follow `prepare` and `readTile` from shared scene time to visible cells. |
| [Runtime](src/app.cpp) | Scheduling, selection changes, pause and recovery. [Desktop](src/desktop.cpp) owns shell placement. |
| [Renderer](src/render.cpp) | Direct3D 11, DXGI, Direct2D and DirectWrite output per monitor. |
| [Cosmic Explorer](src/solar_explorer.cpp) | Sampling, projection and scene layers. [Astronomical time](src/astronomical_time.cpp) builds independently. |
| [Manager](src/manager/main.cpp) | Win32 controls, [preview](src/manager/preview.cpp) and [readout formatting](src/manager/scene_readout.hpp). |
| [Configuration](src/config.cpp) | Validation, [local storage](src/control/store.cpp) and [control pipe](src/control/pipe.cpp). |

See the [architecture guide](docs/architecture/README.md) for module boundaries and the [maintenance audit](docs/audits/2026-12-14-maintenance.md) for test coverage and remaining risks.
