# PaperEngine architecture

## Source map

| Directory | Where to start |
|---|---|
| [engine](../../src/engine) | Follow [prepare and readTile](../../src/engine/animation.cpp) from shared scene time to visible cells. Grid math, playback, clips and procedural generators live here. |
| [runtime](../../src/runtime) | [Controller](../../src/runtime/app.cpp), Windows desktop placement, monitor discovery, input, tray, configuration and resource templates. |
| [rendering](../../src/rendering) | [DirectWrite output](../../src/rendering/render.cpp), planetary materials, lighting and their embedded maps. |
| [explorer](../../src/explorer) | [Scene sampling](../../src/explorer/solar_explorer.cpp), picking, time, ephemerides, satellite tracks and galactic views. |
| [manager](../../src/manager) | [Window and controls](../../src/manager/main.cpp), previews, library, dialogs and connection worker. |
| [control](../../src/control) | Local IPC and persisted selection shared by both processes. |

See the [repository review](../audits/repository-layout.md) for the previous tree and the evidence behind the file recommendations.

<a id="runtime-und-manager-ab-v030"></a>
## Runtime and manager

`PaperEngine.exe` owns the controller, wallpaper windows, desktop clock, tray and local control channel. `PaperEngine.Manager.exe` owns the library, preview output and a separate playback clock. Both use the same generator, parser, scheduling and rendering code. Closing the manager stops its workers and preview. A deliberate runtime shutdown also closes a connected manager. After unexpected pipe loss the manager can reconnect. See the [original process split](v0.3.0-proposal.md).

<a id="steuerkanal"></a>
### Local control

[Pipe code](../../src/control/pipe.cpp) uses four local duplex endpoints named `\\.\pipe\PaperEngine.v1.<session>.<logonSid>.<slot>`. The endpoints reject remote clients. Peers check session, logon and integrity level. Mutation and subscription require the installation's executables. The portable installation shares its user's trust boundary.

Each frame has a little-endian 32-bit length followed by one UTF-8 JSON object up to 64 KiB. `Hello` negotiates protocol 1. `GetState` reads the instance, revisions, sequence, selection and playback. `WatchState` waits for changes. `GetTopology` pages through versioned monitor rectangles. `GetStats` reads counters. Other operations include `ReloadConfig`, `SetPaused`, `ReloadTopology`, `Shutdown` and `ResetStats`.

`ApplySelection` supplies the expected instance and both revisions. `Accepted` means validation is pending. `Applied` confirms installation. Invalid input can produce `Rejected`, competing updates `Conflict` and concurrent commits `Busy`. Request IDs identify retries and `lastRequestId` records durable completion. The loader prepares CPU data in a WinRT apartment. The controller handles windows, GPU resources and playback. Review [selection loading](../../src/runtime/selection_loader.cpp) and [commit and installation](../../src/runtime/app.cpp) together.

### Storage

Paths below are relative to `%LOCALAPPDATA%\PaperEngine` or `%LOCALAPPDATA%\PaperEngine.Portable`.

| Path | Contract |
|---|---|
| `active.json` and `active.bak` | Format 1, store revision, last request ID, selection, profile and full config. |
| `Library/items/<uuid>/manifest.json` | Manifest 1 with clip ID, name, local `clip.json`, preview and optional metadata. |
| `Library/presets/<uuid>.json` | Preset ID, wallpaper ID, name and overrides. Legacy compatibility is tested in [manager_store](../../tests/unit/manager_store.cpp). |
| `Library/profiles/<uuid>.json` | Profile 1 with calibration by device path. |
| `Library/library-settings.json` | Favorites keyed by stable item or preset ID. |
| `Cache/thumbnails/*.png` and `Cache/satellites` | Disposable preview images and offline orbital elements. |

<a id="procedural-lab-ab-v040"></a>
## From scene to glyphs

The [parameter catalog](../../src/engine/parameters.cpp) feeds the parser and editor. The `generatorParameters` capability identifies extended options. See [parameter contracts](v0.4.0-parameters.md). In [animation.cpp](../../src/engine/animation.cpp), `prepare` samples one scene at the shared media time. `readTile` lends visible cells to each output. Waves use per-view scratch storage. Clips and the torus can share rows of a finite raster. Tile storage must stay valid through drawing. Source identity and `visualId` let a valid output skip unchanged content. New targets, palettes and changed sources invalidate that state.

Cosmic Explorer combines the [simulation clock](../../src/explorer/astronomical_time.cpp), [ephemerides](../../src/explorer/ephemerides.cpp), camera and [scene sampling](../../src/explorer/solar_explorer.cpp). The manager prepares time, horizon dimensions and galactic object details in [scene_readout.hpp](../../src/manager/scene_readout.hpp).

To trace a change to the object panel, start with `galacticReadout`. It selects the catalog entry, labels and units and returns four label/value pairs plus the object description and source. [Readout tests](../../tests/unit/scene_readout_tests.cpp) cover formatting without opening a window. In [main.cpp](../../src/manager/main.cpp), `updateSceneReadout` passes the result to `showGalactic`, which assigns the Win32 controls.

<a id="smooth-playback-in-v021"></a>
## Smooth playback

Active time excludes full pauses. Playback anchors map it to integer microseconds and preserve position across speed changes. A clip selects the first cumulative frame end strictly after media time, wrapping for loops. An exact boundary selects the new frame. Static images can hold until an event.

Slot `n` starts at the grid origin plus `floor(n × clock units per second / fps)`. A late wake consumes the latest reached slot and skips missed ones. For a discrete boundary the scheduler can use a slot up to 1 ms early, capped at half a period. It waits until both slot and boundary have arrived. A 17/17/16 ms loop at 60 FPS can therefore run at 0, 17, 34, 50, 67 and 84 ms. After a delayed wake at 52 ms it evaluates the current frame directly.

Track tick spacing, render duration including Present, ETW presents and correlated display changes separately. One successful DXGI call per changed visible target does not establish simultaneous scan-out. Recovered targets may redraw between ticks. See [timing tests](../../tests/unit/timing_tests.cpp).

<a id="vertikaler-monitorversatz"></a>
<a id="projektion-und-diagnose-in-v022"></a>
<a id="physische-karte-und-unabhängige-achsen-in-v023"></a>
## Projection and calibration

Native display rectangles are half-open. Negative origins are valid. Subtract the monitor origin to obtain local pixels. Floor world coordinates for the first visible cells and clip partial edges at draw time. Gaps do not require a framebuffer. In automatic mode world coordinates match desktop pixels. Calibration changes the projection while the window retains its native bounds.

The [desk profile template](../../examples/calibration-27g2g8-wave.json) uses placeholder device IDs for a portrait PL2792Q, the central 27G2G8 and an LG HDR 4K at 150% Windows scaling. The center and right visible lower edges align. The LG top sits 53 mm higher. Gaps are 10 mm and 20 mm. `scale` and optional `scaleY` map world units to pixels. Offsets locate the origin. `referenceRaster` preserves reference sampling during magnification. Windows DPI alone cannot determine these distances.

The physical map starts at the minimum unrounded world coordinates. [Diagnostic diagonals](../../examples/calibration-27g2g8-diagnostic-map.json) cross the shared vertical strip when possible. The synthetic offset test moves the left origin from (−1440, −1236) to (−1440, 137) beside a 1920 × 1080 center. Only rows 137 through 1079 touch the center. See the [offset test](../../tests/desktop/offset_preview.py).

## Windows lifecycle

The controller waits for messages and a high-resolution one-shot timer. Manual pause and lock suspend regular checks. Automatic coverage still needs periodic visibility checks. [Shell placement](../../src/runtime/desktop.cpp) validates parent, bounds and stacking order. An unavailable shell can cause a labelled preview fallback.

A rebuild takes a display snapshot before reusing matching windows. Preview matching includes DPI and work area. Each viewport has a swap chain backed by a shared D3D11 device. Ordinary topology changes can retain the device and fonts. Device loss requires resource recovery. Window destruction invalidates the stored handle. Incomplete topology suspends simulation and retries with backoff. For portability boundaries see the [audit](../audits/2026-12-14-maintenance.md#platform-boundaries).
