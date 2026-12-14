# Using PaperEngine

## Preview and apply

The German control names below match the application. In **Bibliothek**, select a wallpaper or preset. Edit parameters under the preview. **Standardwerte** resets generator parameters, **Zurücksetzen** reloads the selection and **Preset speichern** saves a copy. **Am Desktop bearbeiten** sends changes after slider release or a short input delay. **Desktop-FPS** accepts whole numbers from 1 through 1,000. **Monitore** shows native and calibrated layouts.

## Cosmic Explorer

Scroll to zoom, drag to orbit and double-click to focus. Type a name or HIP identifier in **Ziel**, then press Enter. Try Alpha Centauri, Orion, the Milky Way or Andromeda. Hypothetical worlds are marked as models. **Zur Erde** returns to Earth. The [nearby star notes](research/v0.9.1.2-nearby-stars.md) describe catalog sources.

- **Zeit …** sets a paused date or follows the system clock with **Jetzt**. Use **Vorwärts**, **Rückwärts** and **Pause** for playback. Keep `horizons-v1.bin` beside both executables. The time dialog identifies the Kepler fallback outside the table or when the file is missing or damaged.
- **Ereignisse …** opens the [event timeline](research/v0.9.2.2-event-timelines.md). Jump to an eclipse or planetary event and scrub the time. **Übernehmen** sends the view to the wallpaper.
- **Mein Standort …** accepts coordinates. You can also right-click the globe. Windows location is optional. **Himmel von hier** shows geometric altitude and azimuth, including targets below the horizon. See the [local sky checks](research/v0.9.2.3-local-sky.md).
- In **Satelliten …**, choose a group and press **Bahndaten aktualisieren**. Search for `25544`, select **Echtzeit** and **Verfolgen**. The cached elements work offline. Expect an age warning beyond three days and no projection beyond fourteen days. See [satellite tracking](architecture/v0.9.0-satellite-tracking.md).

With Cosmic Explorer active, show the desktop with Win+D. Ctrl+Alt+Space toggles interaction. Home shows the system overview and Esc releases the desktop. Use the tray or start with `--interaction-key J` for Ctrl+Alt+J if the default is taken. Camera changes are session-local until saved as a preset.

## Configuration and clips

The regular runtime uses the last confirmed selection or its bundled defaults. Use `--config` for an explicit JSON file. Older animations accept schema 1. New generators use schema 2 and `generatorVersion`. See the [examples](../examples) and [parameter reference](architecture/v0.4.0-parameters.md).

| Setting | Meaning |
|---|---|
| `fps` | Target rate. A startup `--fps` overrides live changes. |
| `animation.type` | Examples include `wave`, `torus`, `starfield`, `particle_flow`, `vortex`, `planet`, `solar_explorer`, `clip` and `geometry`. |
| `animation.ramp` | Ten printable ASCII characters starting with a space for the wave. |
| `animation.originCell` and `sizeCells` | Signed world origin for torus or clip. Torus dimensions default to 160 by 90 cells. |
| `animation.file` | Required clip JSON path. |
| `playback.speedPermille` and `loop` | Positive integer speed, 1,000 for normal playback. Clips loop by default or hold their last frame. |
| `palette` | Opaque `#RRGGBB` foreground and background. |
| `budgets` | Default input limit of 8 MiB per clip and 32 MiB for concurrent resident animation data. |

Run these commands from the repository root. Preserve trailing spaces, printable ASCII and complete rows. Each frame has a positive integer `durationMs`. Manifest order determines playback. `pack --pad` fills short lines.

```powershell
python -B tools/clip.py unpack examples/segel.json build/segel-edit
python -B tools/clip.py pack build/segel-edit/manifest.json build/segel.json
```

After editing the selected file, run the same runtime executable with `--apply-config`. Check the log for `config applied` or `config rejected` after queueing. Use `--pause`, `--resume`, `--reload` for topology, `--stats` for counters and `--stop` to quit. `--log` selects the log path. `--profile-animation` adds preparation and tile timings. The standalone `ascii_torus.py` is a terminal reference.

## Check the desktop

Quit PaperEngine first. The repository ships placeholder device IDs. To check physical calibration, use a local copy with matching monitor paths. The following command uses Windows coordinates on unmatched displays. Press Win+D to inspect the result.

```powershell
.\build\windows-release\PaperEngine.exe --config .\examples\calibration-27g2g8-wave.json --seconds 15
```

Look for moving glyphs on each monitor, continuity across the bezels and usable icons. For fixed diagonals use [the diagnostic map](../examples/calibration-27g2g8-diagnostic-map.json). A `ready mode=wallpaper` log entry establishes shell setup. Check actual pixels separately. Other machines should use their own device paths or the Windows layout. See [projection and calibration](architecture/README.md#projection-and-calibration).
