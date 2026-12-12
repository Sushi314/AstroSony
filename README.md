# AstroSony

AstroSony is an offline native camera-control and astronomical image acquisition application in early development. Its primary hardware target is the Sony A7 IV. The C++20 and Qt 6 Widgets application includes a clearly identified simulator and an optional Sony SDK backend. The user reports successful A7 IV connection, ISO and shutter adjustments, date-based capture and original ARW transfers, three-frame Light, Dark and Flat sequences, and automatic USB reconnection. A subsequent user-operated 31-second externally timed BULB acquisition transferred the original ARW successfully. The 31,000 ms command interval was measured by AstroSony; the mechanical shutter timing was not independently measured. See [TESTING](TESTING.md) for the exact verification scope.

## Build

Install a compatible Qt 6 MSVC x64 development kit including Widgets and Test, Visual Studio 2022 C++ tools and CMake. Qt 6.8.2 compatibility is a project requirement but has not yet been tested. On Windows, double-click `AstroSony Developer Command Prompt.bat` to initialize the Visual Studio x64 tools, CMake, CTest and a Qt kit under `C:/Qt`. To select another kit, set `ASTROSONY_QT_ROOT` to its directory before calling `tools/dev-env.cmd` from a Command Prompt. Then run:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The development prompt discovers the latest installed Qt 6 MSVC 2022 x64 kit under `C:/Qt` by default; it does not store its path in shared source. Alternatively, configure from an x64 developer prompt with `-DCMAKE_PREFIX_PATH="C:/path/to/Qt/6.x.x/msvc2022_64"`. On Windows, the build runs the selected kit's `windeployqt` and places Qt runtime files beside each executable. The user reported successful deployment, and the earlier launcher was verified with Qt absent from PATH. The current hardware-test Release is `build/Release/AstroSony.exe`; the launcher uses it when available, with `build-hardware/Release/AstroSony.exe` as a fallback. The MSVC runtime is also required. See [DEPENDENCIES](DEPENDENCIES.md) and [TESTING](TESTING.md) for details.

Full-resolution RAW decoding uses an optional separately supplied LibRaw installation or build. Configure CMake with `-DASTROSONY_LIBRAW_ROOT="C:/path/to/libraw"`, containing `libraw/libraw.h`, `lib/libraw.lib` and `bin/libraw.dll` on Windows. The local build uses the ignored `build-libraw/` directory; it is not committed. CMake searches system library and include paths on platforms with packaged LibRaw. If LibRaw is not available, embedded JPEG previews remain available but full-resolution RAW decoding is unavailable. Windows deployment copies the configured LibRaw DLL beside built executables. See [DEPENDENCIES](DEPENDENCIES.md) and [LICENSES](LICENSES.md) for source, build and licensing details.

Optional FITS export uses CFITSIO. CMake searches system include and library paths, or accepts `ASTROSONY_CFITSIO_INCLUDE_DIR` and `ASTROSONY_CFITSIO_LIBRARY`; on Windows, set `ASTROSONY_CFITSIO_RUNTIME` to the matching DLL for deployment. If CFITSIO is unavailable, the export action is disabled. Both dependencies are configured in the local Windows build; they are not committed to Git.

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
4. Configure the camera's PC Remote still-image destination to include the host computer; AstroSony does not change this setting automatically. Choose a writable capture destination; AstroSony remembers it. Capture one image with a confirmed non-BULB shutter speed. The originals should appear under the local exposure-start date, `YYYY-MM-DD`, with Sony filenames retained. A numerical suffix prevents collisions, shared by corresponding RAW and JPEG files. Existing photographs are not reorganized. Files are first received in private application-data staging; incomplete files are retained there for recovery and their path is logged.
5. When no exposure or transfer is active, intentionally unplug USB and verify that AstroSony reports disconnection. Reconnect the same camera and cable; the application should rediscover the same device and reconnect. Verify that reported settings refresh and live view resumes if it was active. To cancel recovery, use **Cancel reconnect**; an intentional software disconnect must not trigger recovery. If reconnection does not occur, capture the diagnostic log rather than assuming success.
6. Choose **Disconnect** and close the application after transfers finish. If the SDK does not deliver a required terminal callback, AstroSony reports that cleanup is waiting; it cannot safely start another Sony connection until the SDK releases the old one.

For a user-operated timed BULB test on the A7 IV:

1. Set the Still/Movie/S&Q dial to **Still** and the exposure mode to **M**. Use **Mechanical Shutter**, turn **Silent Mode** off, select **Single Shooting** drive and disable the camera's own interval shooting. Sony lists electronic shutter, continuous and bracket drive modes, and interval shooting as incompatible with BULB; silent mode locks the camera to electronic shutter. See Sony's [BULB shooting](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000640135.html) and [Silent Mode](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000649021.html) guides.
2. Select **BULB** on the camera or in AstroSony and set a short duration in seconds. The SDK 2.02 compatibility table does not list the internal BULB timer setting for ILCE-7M4; if a successful properties read omits it, AstroSony permits conventional externally timed BULB on that model. On other cameras, an available internal timer must report **Off**; **On** or an unknown/unavailable state prevents the exposure. AstroSony does not change the camera's timer. Camera prerequisites that cannot be read through the SDK must be checked on the camera.
3. Initiate a short exposure and observe the countdown and transfer. Wait for all expected files to be verified and saved before starting another. Then try **Stop** on a separate short exposure and inspect the camera's state. A successful SDK release command is not confirmation that the shutter closed; a blocked SDK call can delay the release. An interrupted result remains unknown and is never automatically retried. Avoid disconnecting during the initial exposure test.
4. Check **Long Exposure NR** in the camera's image-quality menu. If enabled, the camera performs noise reduction after an exposure for the same duration as the shutter was open and cannot shoot during that time ([Sony guide](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000656583.html)). AstroSony allows an additional exposure-length period plus its transfer allowance before the BULB capture times out; it does not change this setting or confirm camera-side processing completion.

The sequence interval begins after all expected image files have been transferred and finalized. Stopping, failure, disconnection or an unknown outcome prevents automatic continuation. Frame type is informational; AstroSony does not calibrate or stack images.

## Image inspection and focusing

When live view is inactive, the latest transferred image is shown if a JPEG or supported embedded RAW preview is available. **Recent captures** opens a session-only thumbnail strip; selecting an image does not stop an active acquisition sequence. **Latest image** returns to the newest capture. Use **Fit**, **1:1**, the mouse wheel and dragging to navigate. The embedded RAW preview is usually smaller than the sensor image; 1:1 means pixels in the image currently displayed.

For a selected ARW, **Full RAW** asynchronously unpacks the visible 16-bit sensor mosaic with LibRaw and displays it as grayscale, without demosaicing, white balance or gamma. Its 1:1 view refers to those sensor pixels. The original ARW and the in-memory sensor samples are never changed by display controls. Full-resolution decoding and viewing can consume substantial memory; unsupported layouts produce an error.

Expand **Histogram / Stretch** to inspect the labeled source. RGB and luminance apply to rendered live view or previews, which are display-encoded. The RAW mosaic histogram represents sensor samples normalized using reported black and white levels; these levels and clipping estimates are not a calibrated scientific measurement. The histogram may sample pixels and identifies this. **Display stretch**, **Auto**, black, white and midtone affect only the displayed image; **Reset** restores the original display.

Expand **Focusing**, enable **Select star**, then click a star in the viewer to magnify and measure it. The crosshair is optional. The display reports HFR and FWHM and a short HFR history, or explains why a measurement is unavailable. Measurements from live view or embedded previews use display-encoded pixels and are not linear scientific measurements. RAW measurements use a 2×2 binned mosaic and report widths in sensor-pixel units; binning affects measured widths. Saturation, low signal and boundaries can make a result invalid. Viewer zoom and pan are software operations. If the camera reports a writable **Camera focus zoom** property, its supported ratios can also be selected and confirmed by SDK readback. The camera chooses its zoom framing; selecting a star in AstroSony does not move the camera's zoom frame. This camera-side control has fake-SDK coverage but requires physical verification.

After loading **Full RAW**, **Export FITS** explicitly creates a separate FITS file; conversion is off unless requested. It writes the unmodified visible 16-bit mosaic and a valid Bayer pattern where available, then reads back and compares every sample and the dimensions before reporting success. It never overwrites an existing file. Exposure, ISO and model are included when available from the RAW metadata; the observation timestamp is omitted because the camera timezone is not independently established. The ARW is preserved. Verify the exported metadata before scientific use.

Open **Diagnostic log** in the application or retrieve `%LOCALAPPDATA%\AstroSony\AstroSony\astrosony.log`. Enable **Verbose SDK diagnostics** there when routine property callbacks and successful reads are needed. Errors remain logged without verbose mode. If the test fails, record the camera model and firmware, Windows version, USB mode, driver status, steps, the exact error and relevant log entries. Logs can contain camera model and diagnostic details; review them before sharing.

See [ARCHITECTURE](ARCHITECTURE.md), [ROADMAP](ROADMAP.md), [DESIGN](DESIGN.md), and [KNOWN_ISSUES](KNOWN_ISSUES.md) for project status and direction.
