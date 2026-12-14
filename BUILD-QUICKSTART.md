# Build and test

The source checkout includes the engine, manager, test fixtures and dependency notices. Build locally and keep the generated data files beside both executables. The calibration examples contain placeholder device IDs. Keep real device paths and personal settings in local copies.

## Windows desktop

Use Windows 11 x64, Visual Studio or Build Tools with Desktop development with C++, the Windows 11 SDK, MSVC x64 and Visual Studio's C++ CMake tools (CMake 3.24+ and Ninja). Install Python 3 on PATH. The script locates Visual Studio using `vswhere`. A machine running the regular binaries needs the matching x64 Visual C++ runtime.

Use a local unlocked Explorer session. Quit any running copy via the PaperEngine tray menu first. The build script configures Ninja, builds Release and runs CTest. Some tests briefly open desktop and preview windows. From PowerShell in the repository root, run

```powershell
.\tools\build.cmd
if ($LASTEXITCODE -eq 0) { .\build\windows-release\PaperEngine.Manager.exe }
```

Open **Explorer** to try Cosmic Explorer or **Bibliothek** to pick another scene. **Aktivieren** starts the wallpaper and **Übernehmen** applies edits. Closing the manager leaves the runtime active. Choose **PaperEngine beenden** in the tray to quit. See the [controls guide](docs/usage.md).

For a five-second standalone preview, close PaperEngine and run

```powershell
.\build\windows-release\PaperEngine.exe --preview --seconds 5 --config .\examples\torus.json
```

After configuration, use an x64 Developer PowerShell with CMake and Ninja on PATH for incremental work.

```powershell
cmake --build build/windows-release --target scene_readout_tests manager_store_tests PaperEngineManager
ctest --test-dir build/windows-release -R '^(scene_readout|manager_store)$' --output-on-failure
```

Run `ctest --test-dir build/windows-release --output-on-failure` for the entire configured suite. The [test index](tests/README.md) separates logic tests, desktop checks and manual probes. `manager_integration` checks preview pixels, IPC, loss of a runtime and reconnection. `calibrated_hotplug` uses fixture displays. It cannot certify physical reconnection. For visible output checks see the [desktop procedure](docs/usage.md#check-the-desktop).

## Headless time library

Use a C compiler, a C++20 compiler with chrono calendar support and CMake 3.24+. Linux and macOS configure only `paper_time`, its bundled ERFA dependency and the clock test. Windows also configures the app, so use the Windows prerequisites and a separate build directory.

```sh
cmake -S . -B build/time -DCMAKE_BUILD_TYPE=Release
cmake --build build/time --target astronomical_time_tests --config Release
ctest --test-dir build/time -C Release -R '^astronomical_time$' --output-on-failure
```

The test covers civil time, leap seconds, pause, reversal and clock limits without opening a window. Linux was tested under Ubuntu on WSL. macOS remains untested. This target does not build the wallpaper on either OS.

## Windows packaging

`.\tools\build.cmd portable` builds the static-runtime pair in `build\windows-portable` without running tests. `PAPER_PORTABLE` refers to Windows distribution. For a local unsigned package use

```powershell
.\tools\package-portable.ps1 -OutputDirectory .\build\package-check
```

The script runs the portable build itself, verifies both executables and writes `PaperEngine-v<version>-Portable-Windows-x64-Unsigned.zip` and a SHA-256 sidecar. Omitting the directory selects `dist`. Use an empty directory to preserve previous unsigned builds. A signed package omits `-Unsigned`. See the [portable instructions](docs/distribution/portable.md) and [historical Windows signing notes](docs/distribution/windows-trust.md). The optional `.\tools\build.cmd compare` uses `build\windows-compare` and the [DirectXTK comparison setup](cmake/DirectXTK.cmake).

## Release numbering

Edit only `project(PaperEngine VERSION …)` in [CMakeLists.txt](CMakeLists.txt) when a release is authorized. The current four-part identifier predates this policy. Future releases use `MAJOR.MINOR.PATCH` with an optional `v` on Git tags only. Increment PATCH for compatible fixes and cleanup, MINOR for compatible features, and MAJOR for incompatible changes after 1.0. During 0.x, explicitly document any compatibility break and migration in the changelog. Keep historical tags and packages intact.

CMake supplies the About label, log and preview version, Windows version resources and the portable build's `paper-version.txt`. Packaging checks both file and product version strings against this value. The fourth numeric field in a Windows binary resource defaults to zero for a three-part release. It is absent from the version string. Compatibility messages in the manager refer to minimum versions of specific capabilities.
