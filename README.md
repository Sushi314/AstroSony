# AstroSony

AstroSony is an offline native camera-control and astronomical image acquisition application in early development. Its primary hardware target is the Sony A7 IV. The C++20 and Qt 6 Widgets application includes a clearly identified simulator and an optional Sony SDK backend. The current Sony implementation adds camera-reported properties, live view, capture and original-file transfers, as well as recovery after USB disconnection. These additions require physical testing. The user previously discovered and connected an A7 IV, then intentionally unplugged its USB cable to test recovery; automatic and subsequent manual reconnection failed in that earlier build. See [TESTING](TESTING.md) for the exact verification scope.

## Build

Install a compatible Qt 6 MSVC x64 development kit including Widgets and Test, Visual Studio 2022 C++ tools and CMake. Qt 6.8.2 compatibility is a project requirement but has not yet been tested. On Windows, double-click `AstroSony Developer Command Prompt.bat` to initialize the Visual Studio x64 tools, CMake, CTest and a Qt kit under `C:/Qt`. To select another kit, set `ASTROSONY_QT_ROOT` to its directory before calling `tools/dev-env.cmd` from a Command Prompt. Then run:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The development prompt discovers the latest installed Qt 6 MSVC 2022 x64 kit under `C:/Qt` by default; it does not store its path in shared source. Alternatively, configure from an x64 developer prompt with `-DCMAKE_PREFIX_PATH="C:/path/to/Qt/6.x.x/msvc2022_64"`. On Windows, the build runs the selected kit's `windeployqt` and places Qt runtime files beside each executable. The user reported successful deployment, and the earlier launcher was verified with Qt absent from PATH. The current hardware-test Release is `build-hardware/Release/AstroSony.exe`, built there because an earlier running application locked `build/Release/AstroSony.exe`; the updated launcher prefers the hardware-test build. The MSVC runtime is also required. See [DEPENDENCIES](DEPENDENCIES.md) and [TESTING](TESTING.md) for details.

## Sony SDK and hardware test

The optional Sony backend currently supports the Windows x64 SDK package. Obtain the SDK under its own terms and extract `SimpleCli.zip` outside tracked source. Configure `ASTROSONY_SONY_SDK_ROOT` to the extracted `SimpleCli` directory, which contains `app/CRSDK` and `external/crsdk`. The local ignored directory `build-sony-sdk` contains this extraction for the current installation. For example, from the developer prompt:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DASTROSONY_SONY_SDK_ROOT="%CD%\build-sony-sdk"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

An empty `ASTROSONY_SONY_SDK_ROOT` builds the simulator alone. The SDK-enabled build deploys its locally supplied runtime beside the executable; this does not establish permission to redistribute it. The SDK's documentation states that its Windows USB driver is required. Refer to the driver installation section of the SDK's `RemoteSampleApp_IM_v2.02.00.pdf`; installation has not been verified here.

For a user-initiated A7 IV test, use a fully charged battery, a data-capable cable and a memory card with sufficient space:

1. Disconnect the camera from a smartphone, turn it on and connect its USB-C port to the PC with a data-capable USB cable. At the camera's USB mode prompt select **Remote Shooting (PC Remote)**. Sony also documents setting **Setup > USB > USB Connection Mode > Remote Shooting** as the default. See Sony's [USB connection mode guide](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000616544.html) and [remote shooting guide](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000656591.html).
2. Double-click `Launch AstroSony.bat`. After the scan, use **Refresh** if needed. Select the detected Sony USB camera by model and choose **Connect**. A confirmed connection shows **Sony camera connected**; an error or absent camera is not a successful connection. The simulator remains a separate selection.
3. Compare battery, exposure mode, ISO, shutter, focus, file format and any available aperture against the camera. Try changing one supported value in AstroSony and verify it on the camera and in the readback. Controls can be unavailable or read-only depending on the camera, lens and settings. A telescope without an electronic lens may not expose aperture. Select **Start live view** and verify the displayed scene.
4. Configure the camera's PC Remote still-image destination to include the host computer; AstroSony does not change this setting automatically. Choose a writable save folder in AstroSony. For an initial image-display test, select JPEG or RAW + JPEG and a confirmed non-BULB shutter speed, then choose **Capture image**. Check the status and inspect the original files in the newly created `AstroSony-...` subdirectory. RAW-only transfers can be saved but have no in-app preview. BULB is displayed as a setting but capture in BULB is currently blocked.
5. When no exposure or transfer is active, intentionally unplug USB and verify that AstroSony reports disconnection. Reconnect the same camera and cable; the application should rediscover the same device and reconnect. Verify that reported settings refresh and live view resumes if it was active. To cancel recovery, use **Cancel reconnect**; an intentional software disconnect must not trigger recovery. If reconnection does not occur, capture the diagnostic log rather than assuming success.
6. Choose **Disconnect** and close the application after transfers finish. If the SDK does not deliver a required terminal callback, AstroSony reports that cleanup is waiting; it cannot safely start another Sony connection until the SDK releases the old one.

Open **Diagnostic log** in the application or retrieve `%LOCALAPPDATA%\AstroSony\AstroSony\astrosony.log`. If the test fails, record the camera model and firmware, Windows version, USB mode, driver status, steps, the exact error and relevant log entries. Logs can contain camera model and diagnostic details; review them before sharing.

See [ARCHITECTURE](ARCHITECTURE.md), [ROADMAP](ROADMAP.md), [DESIGN](DESIGN.md), and [KNOWN_ISSUES](KNOWN_ISSUES.md) for project status and direction.
