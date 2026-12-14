# Choosing a test

Start with the [build instructions](../BUILD-QUICKSTART.md). Run `ctest --test-dir build/windows-release -N` to list the tests in your Windows build. To check a change to the manager's object panel, run

```powershell
ctest --test-dir build/windows-release -R '^scene_readout$' --output-on-failure
```

| Directory | What runs here |
| --- | --- |
| [unit](unit/) | Logic and file tests without an interactive desktop. [core_tests.cpp](unit/core_tests.cpp) serves multiple CTest cases. [clip_files.py](unit/clip_files.py) drives the clip reader with generated files. Some tests use Windows APIs. Only [astronomical_time](unit/astronomical_time_tests.cpp) is configured on non-Windows hosts. |
| [desktop](desktop/) | Windows runtime, preview and manager checks. Use an unlocked Explorer session and quit PaperEngine first. [fixture_displays.cpp](desktop/fixture_displays.cpp) supplies simulated display changes. Physical hotplug needs a separate check. |
| [fixtures](fixtures/) | Reference observations and vectors used by the tests. [benchmark_fixtures.py](fixtures/benchmark_fixtures.py) is a manual generator for historical benchmark inputs. |

## Desktop checks

CTest runs `lifecycle`, `offset_preview`, `measured_preview`, `reference_wave_raster`, `calibrated_preview`, `topology_recovery`, `calibrated_hotplug`, `animation_switch` and `manager_integration` in the Windows suite. For visible output, follow the [desktop procedure](../docs/usage.md#check-the-desktop).

Other scripts include shared helpers and manual probes. For example, [galactic_desktop.py](desktop/galactic_desktop.py) exercises the Explorer and [stability_probe.py](desktop/stability_probe.py) monitors a longer run. Check each script's prerequisites and arguments before running it. The [repository inventory](../docs/audits/repository-layout.md) records their uses. Historical timing results describe the original build and hardware.
