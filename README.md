# AstroSony

AstroSony is an offline native camera-control and astronomical image acquisition application in early development. Its intended primary hardware target is the Sony A7 IV. The initial development foundation uses C++20, Qt 6 Widgets, CMake and a clearly identified simulated camera. Sony hardware integration and physical verification are future milestones. On the initial Windows machine CMake reached dependency discovery but could not find Qt 6, so the application and tests have not yet been compiled or run, and no rendered screenshot is available.

## Build

Install a compatible Qt 6 MSVC x64 development kit including Widgets and Test, Visual Studio 2022 C++ tools and CMake. In an x64 Visual Studio developer prompt, set `CMAKE_PREFIX_PATH` to the Qt kit directory, then run:

```powershell
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="C:/path/to/Qt/6.x.x/msvc2022_64"
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The Qt path above is an example; use the installed kit's actual location and name. The output executable is under the build directory, typically `build/Debug/`. Qt runtime DLLs must be available, for example through the matching kit's `bin` directory on PATH during development. These instructions require verification on the chosen Qt kit. See [DEPENDENCIES](DEPENDENCIES.md) for environment findings and [TESTING](TESTING.md) for testing expectations.

The SDK is not bundled or used by the initial simulator. See [ARCHITECTURE](ARCHITECTURE.md), [ROADMAP](ROADMAP.md), [DESIGN](DESIGN.md), and [KNOWN_ISSUES](KNOWN_ISSUES.md) for project status and direction.
