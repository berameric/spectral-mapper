# Developer guide

## Build

Requirements: CMake ≥ 3.20, a C++17 compiler, Qt 6 (Widgets, PrintSupport).
No Andor or Thorlabs SDK is needed to build: the Andor library is loaded at runtime.

**Windows** (Visual Studio 2022, Qt 6.5+ for MSVC 64-bit):

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.5.3/msvc2019_64
cmake --build build --config Release
ctest --test-dir build -C Release
windeployqt build/Release/SpectralMapper.exe
```

**macOS / Linux** (development only; the release target is Windows):

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

## Tests

| Test | What it covers |
|---|---|
| `core_tests` | spectrum file format against a real LabVIEW file, settings file |
| `scan_test` | whole workflow on simulated devices: connect, hardware check, manual moves during live, background, mapping, STOP, disconnect/reconnect |
| `mdt_test` | the MDT693B driver against a fake controller on a pseudo-terminal, including a pulled cable (macOS/Linux only) |

`ui_snapshot` renders the window with simulated devices to a PNG, to review the
layout without a display: `QT_QPA_PLATFORM=offscreen build/ui_snapshot ui.png [raman|check]`.

The simulated devices (`cameraBackend = sim`, `stageBackend = sim`) exist only
for these tests; the window does not offer them.

## Code layout

| File | Role |
|---|---|
| `src/Devices.h` | `Camera` and `Stage` interfaces, `DeviceError` |
| `src/AndorCamera.cpp` | Andor SDK2 (runtime-loaded `atmcd64d.dll` / `libandor.so`) |
| `src/Mdt693bStage.cpp` | Thorlabs MDT693B over a serial port (ASCII `xvoltage=` …) |
| `src/KinesisStage.cpp` | closed-loop NanoMax via Thorlabs Kinesis: KPC101 K-Cubes (`KPC_…`) or BPC303 (`PBC_…`), runtime-loaded DLLs |
| `src/SerialPort.cpp` | serial port for Windows and POSIX, port listing |
| `src/Sim*.cpp` | simulated devices for tests |
| `src/Controller.cpp` | owns the devices; runs every hardware call on one worker thread (live, mapping, hardware check, safe disconnect, lost-connection detection) |
| `src/SpectrumFile.cpp` | pixel → wavelength / Raman axis, legacy file format |
| `src/Settings.cpp` | `mapping.ini` |
| `src/MainWindow.cpp` | the Qt window; polls `Controller::snapshot()` every 100 ms |
| `third_party/qcustomplot` | plotting (GPL-3.0) |

**Adding a stage controller**: implement `Stage`
in a new `src/<Name>Stage.cpp`, add a `make<Name>Stage()` factory to
`Devices.h`, select it in `Controller::connectMissing()` and add an entry to the
stage list in `MainWindow::buildTopBar()`.

## Data file format

Name `<X>x-<Y>y.txt` with three decimals. Content: one line per pixel,
`pixel \t wavelength_nm \t raman_cm-1 \t counts`, six decimals, CRLF line
endings, no header. Wavelength is linear from *Lower* to *Upper*; Raman shift
is `1e7/laser − 1e7/wavelength`.

## Making a release

1. Update `project(SpectralMapper VERSION x.y.z …)` in `CMakeLists.txt`,
   `CHANGELOG.md` and `docs/RELEASE_NOTES.md`.
2. Commit, then tag and push:
   ```
   git tag vx.y.z
   git push origin main vx.y.z
   ```
3. GitHub Actions builds, tests and publishes the release with
   `SpectralMapper-vx.y.z-windows-x64.zip`.
