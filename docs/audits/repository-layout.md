# Repository layout and file review

Base for this reorganization: `codex/maintenance-audit` at `efbc3b7`. The public import is `706ee61`. [Build instructions](../../BUILD-QUICKSTART.md) · [Architecture](../architecture/README.md) · [Earlier code review](2026-12-14-maintenance.md)

## Source tree

Before the move, 77 files sat directly in `src`. The tree below groups filenames for readability. A stem includes its matching header where present.

```text
src/
├── animation, clip, core, geometry, parameters, planet, procedural, torus, universe, vortex
├── app, clip_file, config, desktop, desktop_input, display, json_file, platform
├── selection_loader, tray, user_paths, version.rc.in, windows.manifest
├── render, earth_land, earth_material, earth_night, earth_night_data
├── planetary_albedo, planetary_lighting, planetary_material
├── astronomical_events, astronomical_time, earth_orientation, eclipse_science
├── ephemerides, galactic, galaxy_field, local_sky, stellar_scene
├── satellite_catalog, satellite_eop, satellite_scene, satellites
├── solar_explorer, solar_interaction, solar_system
├── control/  (4 files)
└── manager/  (19 files)
```

After the move, all 100 files have a home under one of six directories.

```text
src/
├── control/    (4)   pipe, store
├── engine/     (18)  animation, clip, core, geometry, parameters, planet,
│                    procedural, torus, universe, vortex
├── explorer/   (27)  astronomical_events, astronomical_time, earth_orientation,
│                    eclipse_science, ephemerides, galactic, galaxy_field,
│                    local_sky, satellite_catalog, satellite_eop, satellite_scene,
│                    satellites, solar_explorer, solar_interaction, solar_system, stellar_scene
├── manager/    (19)  main, preview, library, connection, dialogs, location, thumbnails, resources
├── rendering/  (13)  render, earth_land, earth_material, earth_night, earth_night_data,
│                    planetary_albedo, planetary_lighting, planetary_material
└── runtime/    (19)  app, clip_file, config, desktop, desktop_input, display, json_file,
                     platform, selection_loader, tray, user_paths, version.rc.in, windows.manifest
```

Start in [engine/animation.cpp](../../src/engine/animation.cpp) for frame selection. [runtime/app.cpp](../../src/runtime/app.cpp) drives it and owns the Windows lifecycle. The manager shares runtime configuration and platform headers. [explorer/solar_explorer.cpp](../../src/explorer/solar_explorer.cpp) samples the scene and uses the planetary material functions in rendering. Those CPU functions still compile into `paper_core`. Only the DirectX output belongs to `paper_render`. The bundled maps stay alongside their consumers. [explorer/astronomical_time.cpp](../../src/explorer/astronomical_time.cpp) still builds as `paper_time` without a desktop.

These directories describe responsibility. They do not impose new library boundaries. For example, `engine/animation.hpp` includes the Explorer source type, while Explorer uses engine raster and vector types. Existing CMake targets and link dependencies remain intact. Cross-directory includes start at `src`. Local headers may use their filename. The manager keeps its own manifest and time-control resources. Both executables use the version template in runtime.

## How to read the inventory

The review searched tracked filenames, Python module imports, C++ and resource references, CMake targets and tests, PowerShell and batch invocations, package contents, examples and Markdown. There was no tracked CI workflow in the reviewed tree. A manual entry point can be valuable without an automated caller. A generated temporary file with the same basename as an example is not evidence that the example is loaded.

**Recommendations only** for legacy scripts and examples. None were removed or relocated. Risk describes the cost of dropping the file or changing its path without updating consumers. The two requested documentation consolidations are marked as complete. English Markdown is the default for new documentation. Historical reports retain their original language. References to excluded local evidence are printed as text.

### Tools and build helpers

| Path | Purpose | Evidence of use or non-use | Recommendation | Risk |
|---|---|---|---|---|
| `ascii_torus.py` | Standalone terminal torus | Mentioned by the early design and usage guide. The native generator builds from `engine/torus.cpp`. No automated caller found. | Move to examples after checking manual shortcuts | Low |
| `tools/build.cmd` | Discover MSVC and build Release | Quickstart and package script call it. Supports portable and comparison builds. | Keep | High |
| `tools/package-portable.ps1` | Stage, verify and archive the Windows pair | Quickstart entry point. Its nine entries are checked by `portable_release.py`. | Keep | High |
| `tools/sign-release.ps1` | Sign staged executables | Invoked by the signed branch of the package script. No signing in this review. | Keep | High |
| `cmake/DirectXTK.cmake` | Optional renderer comparison and font atlas | Included only with `PAPER_COMPARE_TK`. Normal builds skip it. | Keep | Medium |
| `tools/measure.ps1` | Collect runtime and presentation metrics | Called by `validate-timing.ps1` and referenced in measurement notes. | Keep | High |
| `tools/validate-timing.ps1` | Replay historical A/B workloads | Defaults name release-020, release-021 and a legacy tree. Consumes 020 fixtures and calls measure. No CTest registration. | Move with its fixture generator to a historical benchmark area after review | Medium |
| `tools/clip.py` | Pack and unpack clip JSON | CMake passes it to `clip_files.py`. Usage guide includes manual commands. | Keep | High |
| `tools/earth-land.py` | Generate Natural Earth land bits | Earth research notes and the embedded land header. Takes an explicit destination. | Keep | Medium |
| `tools/earth-night.py` | Generate the city-light atlas | Night-light notes and `rendering/earth_night.cpp`. Default destination follows the move. | Keep | Medium |
| `tools/planetary-albedo.py` | Generate surface maps | Planetary data notes and `rendering/planetary_material.cpp`. Default destination follows the move. | Keep | Medium |
| `tools/eclipse-audit-reference.py` | Independent ERFA and DE440s check | Referenced by the eclipse accuracy audit. Requires external data. | Keep | Medium |
| `tools/horizons-data.py` | Generate Horizons table, manifest and reference vectors | Produces the offline data used by the app and astronomy tests. Manual network tool. | Keep | High |
| `tools/satellite-reference.py` | Independent ISS propagation check | Reads `tests/fixtures/satellite-iss.csv` and an IERS input. Documented in the SGP4 research. | Keep | Medium |

### Automated tests and shared probes

| Path | Purpose | Evidence of use or non-use | Recommendation | Risk |
|---|---|---|---|---|
| `tests/desktop/animation_switch.py` | Live selection and pause | CTest `animation_switch` | Keep | High |
| `tests/unit/clip_files.py` | Clip file round trips and rejection | CTest `clip_files` | Keep | High |
| `tests/desktop/lifecycle.ps1` | Runtime startup and shutdown | CTest `lifecycle` | Keep | High |
| `tests/desktop/manager_integration.py` | Preview pixels and IPC | CTest `manager_integration` and imports from desktop journeys | Keep | High |
| `tests/desktop/offset_preview.py` | Preview pixels for offset and calibrated fixtures | Three default CTest cases and shared capture helpers | Keep | High |
| `tests/desktop/reference_raster.py` | Magnified DirectWrite raster comparison | CTest `reference_wave_raster` | Keep | High |
| `tests/desktop/topology_recovery.py` | Simulated display changes | CTest `topology_recovery` and `calibrated_hotplug` | Keep | High |
| `tests/desktop/recovery_resources.py` | GUI and input resource accounting | Imported by `topology_recovery.py` | Keep | High |
| `tests/desktop/desktop_probe.py` | Discover shell views and sample glyph masks | Imported by manager, preview, recovery and desktop tests. Also runs directly. | Keep | High |
| `tests/desktop/cover_windows.py` | Bounded coverage window | Used by measure, events and expose helpers | Keep | High |
| `tests/desktop/expose_desktop.py` | Temporarily expose covered displays | Called by measure and multiple desktop journeys | Keep | High |
| `tests/desktop/cpu_sampling.py` | Process accounting samples | `tools/measure.ps1` selects it for CPU sampling | Keep | Medium |
| `tests/desktop/events_tray.ps1` | Tray interaction helper | `events_desktop.py` invokes it | Keep | Medium |
| `tests/desktop/icon_probe.ps1` | Check desktop icon selection and restoration | Accepts a list HWND. No direct caller found. Distinct from a wallpaper pixel test. | Keep pending manual workflow check | Medium |

### Manual validation and historical fixtures

| Path | Purpose | Evidence of use or non-use | Recommendation | Risk |
|---|---|---|---|---|
| `tests/fixtures/benchmark_fixtures.py` | Deterministic 020 workloads | Its output naming matches `validate-timing.ps1`. No direct runner found. | Move with the historical timing helper after review | Medium |
| `tests/desktop/astronomical_desktop.py` | Time dialog and source changes | Standalone Windows journey. Uses the calibrated example and shared preview helpers. | Keep | Medium |
| `tests/desktop/desktop_interaction.py` | Native gestures and hotkey | Also imported by events, galactic and satellite tests | Keep | High |
| `tests/desktop/events_desktop.py` | Events, tray, local sky and timeline | Standalone stages and a separate tray helper. Local-site stage requires a clean observer store. | Keep | High |
| `tests/desktop/galactic_desktop.py` | Target controls and galactic views | Manual entry point with real wallpaper and preview checks | Keep | Medium |
| `tests/desktop/galactic_zoom.py` | Rapid wheel sequence | Uses desktop interaction and runtime state. No CTest caller found. | Keep | Medium |
| `tests/desktop/night_lights_desktop.py` | Day and night output comparison | Explicit manager and desktop capture workflow | Keep | Medium |
| `tests/desktop/physical_seam_probe.py` | Two-build physical seam comparison | Imported by wave band probe and reads two older calibration variants | Keep | High |
| `tests/desktop/planet_desktop.py` | Repeatable planet poses and HWND capture | Shared window reader used by solar and stellar journeys | Keep | High |
| `tests/desktop/planetary_visuals_desktop.py` | Planet and ring captures | Supports the documented gallery and provides helpers for later journeys | Keep | High |
| `tests/desktop/portable_release.py` | ZIP contents and first use | Separate release script. Its runtime state helpers have several importers. | Keep | High |
| `tests/desktop/recovery_probe.py` | Observe a running test PID | Recovery plan reference. Operates independently of the synthetic topology runner. | Keep | Medium |
| `tests/desktop/satellite_desktop.py` | Native satellite controls and state | Standalone journey using desktop and manager helpers | Keep | Medium |
| `tests/desktop/solar_navigation.py` | Zoom, focus and return to Earth | Standalone camera journey using actual preview pixels. No automated caller found. | Keep | Medium |
| `tests/desktop/stability_probe.py` | Long-duration process sampling | Earlier implementation plan describes the sustained run. No CTest registration. | Keep | Medium |
| `tests/desktop/stellar_approach_desktop.py` | Sirius approach comparison | Separate reference and candidate poses in a manual test | Keep | Medium |
| `tests/desktop/stellar_desktop.py` | Search, aliases and catalog destinations | Checks HIP search and distinct Alpha Centauri targets. Different coverage from approach. | Keep | Medium |
| `tests/desktop/wave_band_probe.py` | Calibrated seam pixel measurements | Cited in geometry research and imports the physical seam helper | Keep | Medium |

### Examples and documentation

| Path | Purpose | Evidence of use or non-use | Recommendation | Risk |
|---|---|---|---|---|
| `examples/calibration-27g2g8.json` | Earlier desk calibration | Explicit A input in `physical_seam_probe.py` | Keep | Medium |
| `examples/calibration-27g2g8-4k.json` | Alternative calibrated raster | B input in seam probe and source for calibrated preview tests | Keep | High |
| `examples/calibration-27g2g8-wave.json` | Desk profile template | CMake copies it into regular builds. Used by store, manager integration and desktop journeys. | Keep | High |
| `examples/calibration-27g2g8-diagnostic-map.json` | Calibrated alignment view | Linked from architecture and usage | Keep | Medium |
| `examples/diagnostic-map.json` | Uncalibrated fixed map | No direct launch found. Can be run without monitor IDs. | Keep | Low |
| `examples/geometry.json` | Animated geometry diagnostic | Recovery test writes its own file of the same name. Manual input remains useful. | Keep | Low |
| `examples/clip.json` | Sample clip configuration | Loads the adjacent Segel asset. Test-local clip files are distinct. | Keep | Low |
| `examples/segel.json` | Bundled clip | CMake, store tests and package manifest require it | Keep | High |
| `examples/torus.json` | Torus preview | Quickstart runs this exact file | Keep | Medium |
| `BUILD-QUICKSTART.txt` and `BUILD-QUICKSTART.md` | Snapshot instructions and current guide | Text file was a redirect on the maintenance branch. All launch steps now live in Markdown. | Consolidate in Markdown, completed | Low |
| `docs/distribution/README.Portable.txt` | Offline package help and credits | ZIP checks expect `README.txt`. Packaging copies the readable [Markdown source](../distribution/portable.md) under that entry name. | Consolidate in Markdown, completed | Low |
| `docs/architecture/v*.md` and `docs/research/*.md` | Historical proposals, implementation and source records | Active guides cite selected records. Older hardware and timing references are historical evidence. | Keep | Medium |
| `docs/distribution/windows-trust.md` | Historical signing and trust review | Linked by the quickstart. Includes separate signed workflows. | Keep | Medium |

## Screenshots and publication checks

The [wide Saturn capture](../screenshots/saturn-desktop.png) combines the three native PaperEngine outputs at calibrated positions. Dark gaps represent areas outside the displays. The [Jupiter preview](../screenshots/jupiter.png) and wide capture come from the project's planetary visuals run. The [system](../screenshots/solar-system.png) and [Saturn](../screenshots/saturn.png) previews come from its Cosmic Explorer navigation run. These are historical application captures from the project, with procedural planet rendering. See the [planetary data notes](../research/v0.7.0-planetary-data.md), [capture script](../../tests/desktop/planetary_visuals_desktop.py) and [navigation test](../../tests/desktop/solar_navigation.py).

The four PNGs contain only image headers, pixel data and end markers. Visual inspection found no desktop UI, account names, coordinates or third-party photographs. No local desktop logs, personal monitor profiles or generated executables are included.

## Checks on the reorganized tree

A fresh local clone at `fdcc419` contained the source move and portable packaging change. Windows x64 Release built from scratch with `tools/build.cmd`. All 41 tests passed in 46.96 seconds, including the manager integration and synthetic topology tests. The standalone torus command opened three preview views. The separate Ubuntu WSL build passed the headless time test.

The portable script built a fresh static-runtime pair. The unsigned archive passed the nine-entry extraction, CRC, default configuration, private-path exclusion, SHA-256 and executable version checks. Its `README.txt` matched the Markdown source byte for byte. The extracted runtime opened a five-second wave preview with three views. The full first-use script requires an empty portable profile. An existing profile was left in place. No signing, physical hotplug, Explorer restart, macOS build or performance comparison was performed.
