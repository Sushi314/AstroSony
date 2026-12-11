# AstroSony

AstroSony is an offline native camera-control and astronomical image acquisition application in early development. Its intended primary hardware target is the Sony A7 IV. The foundation uses C++20, Qt 6 Widgets, CMake and a clearly identified simulated camera. Sony hardware integration and physical verification are future milestones. On Windows with Qt 6.8.3, Debug and Release builds and both automated tests passed after the latest layout adjustment. The simulator has also been launched and a synthetic capture displayed. See [TESTING](TESTING.md) for the scope and remaining verification.

## Build

Install a compatible Qt 6 MSVC x64 development kit including Widgets and Test, Visual Studio 2022 C++ tools and CMake. Qt 6.8.2 compatibility is a project requirement but has not yet been tested. On Windows, double-click `AstroSony Developer Command Prompt.bat` to initialize the Visual Studio x64 tools, CMake, CTest and a Qt kit under `C:/Qt`. To select another kit, set `ASTROSONY_QT_ROOT` to its directory before calling `tools/dev-env.cmd` from a Command Prompt. Then run:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The development prompt discovers the latest installed Qt 6 MSVC 2022 x64 kit under `C:/Qt` by default; it does not store its path in shared source. Alternatively, configure from an x64 developer prompt with `-DCMAKE_PREFIX_PATH="C:/path/to/Qt/6.x.x/msvc2022_64"`. On Windows, the build runs the selected kit's `windeployqt` and places Qt runtime files beside each executable. The user reported successful deployment, and the launcher was verified with Qt absent from PATH. Double-click `Launch AstroSony.bat` or `build/Release/AstroSony.exe` to launch the Release; the MSVC runtime is also required. See [DEPENDENCIES](DEPENDENCIES.md) and [TESTING](TESTING.md) for details.

The SDK is not bundled or used by the initial simulator. See [ARCHITECTURE](ARCHITECTURE.md), [ROADMAP](ROADMAP.md), [DESIGN](DESIGN.md), and [KNOWN_ISSUES](KNOWN_ISSUES.md) for project status and direction.
