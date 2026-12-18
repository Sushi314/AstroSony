# AstroSony

AstroSony is an offline native camera-control and astronomical image acquisition application for Sony cameras, with the Sony A7 IV as its primary hardware target. It uses C++20, Qt 6 Widgets and one cross-platform camera backend with a clearly identified simulator. The focused workspace provides photographic exposure controls, live view, manual focus and AF-C operation, RAW/JPEG capture, timed BULB exposures, date-based organization, capture sequences, temporary-transfer synchronization for camera-only mode, recent captures and embedded image previews.

![AstroSony dark camera-control workspace](docs/screenshots/astrosony-wslg.png)

The stable v0.1.0 baseline was tested by the owner on Windows and native Astroberry. Physical A7 IV testing on Windows covered connection, property changes, MF and AF-C capture, live view, standard and timed BULB acquisition, RAW transfer, sequences, storage modes and USB reconnection.

This v0.2.0 development branch adds [AstroSony for Ekos](docs/INDI.md) to the Debian package. Its independent INDI CCD driver uses the same Sony backend. Native Astroberry INDI capture and a real plate solve still need verification.

## Build

For Astroberry OS 3.2 amd64 with INDI 2.2.1, use the Astroberry build. Replace `VERSION` with the build timestamp. The [stock Debian variant](DEBIAN13.md) targets a different INDI ABI.

```sh
sudo apt install ./astrosony_0.2.0+VERSION.astroberry_amd64.deb
```

The package bundles the permitted Sony runtime and notices; no SDK, Qt, development tools, environment variables or separate installer are required on the target. See [DEBIAN13](DEBIAN13.md) for package and USB details. Windows users can use the deployed [AstroSony executable](build/Release/AstroSony.exe) or the project launcher after installing the Windows runtime prerequisites.

Install a compatible Qt 6 MSVC x64 development kit including Widgets and Test, Visual Studio 2022 C++ tools and CMake. Qt 6.8.2 has been tested on Debian WSL; Windows testing used Qt 6.8.3. On Windows, double-click `AstroSony Developer Command Prompt.bat` to initialize the Visual Studio x64 tools, CMake, CTest and a Qt kit under `C:/Qt`. To select another kit, set `ASTROSONY_QT_ROOT` to its directory before calling `tools/dev-env.cmd` from a Command Prompt. Then run:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The development prompt discovers the latest installed Qt 6 MSVC 2022 x64 kit under `C:/Qt` by default; it does not store its path in shared source. Alternatively, configure from an x64 developer prompt with `-DCMAKE_PREFIX_PATH="C:/path/to/Qt/6.x.x/msvc2022_64"`. On Windows, the build runs the selected kit's `windeployqt` and places Qt runtime files beside each executable. The user reported successful deployment, and the earlier launcher was verified with Qt absent from PATH. The current hardware-test Release is `build/Release/AstroSony.exe`; the launcher uses it when available, with `build-hardware/Release/AstroSony.exe` as a fallback. The MSVC runtime is also required. See [DEPENDENCIES](DEPENDENCIES.md) and [TESTING](TESTING.md) for details.

The standalone viewer uses embedded JPEG previews. Only the INDI driver decodes sensor data and sends FITS images. Original files remain unchanged.

## Sony SDK and hardware test

The Sony backend has been physically tested with the Windows x64 SDK and the Debian package bundles the Linux runtime. Developers building a new package need the locally licensed Linux SDK distribution as described in [DEBIAN13](DEBIAN13.md); SDK binaries remain outside Git. Sony's agreement and the supplied third-party notices govern redistribution.

For Windows development, an empty `ASTROSONY_SONY_SDK_ROOT` builds the simulator alone. An SDK-enabled build uses the locally licensed Windows SDK and deploys its runtime beside the executable for development; the release package described above is the supported Debian distribution path. The SDK's documentation states that its Windows USB driver is required. Refer to the driver installation section of the SDK's `RemoteSampleApp_IM_v2.02.00.pdf`; installation has not been verified here.

For a user-initiated A7 IV test, use a fully charged battery, a data-capable cable and a memory card with sufficient space:

1. Disconnect the camera from a smartphone, turn it on and connect its USB-C port to the PC with a data-capable USB cable. At the camera's USB mode prompt select **Remote Shooting (PC Remote)**. Sony also documents setting **Setup > USB > USB Connection Mode > Remote Shooting** as the default. See Sony's [USB connection mode guide](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000616544.html) and [remote shooting guide](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000656591.html).
2. Double-click `Launch AstroSony.bat`. After the scan, use **Refresh** if needed. Select the detected Sony USB camera by model and choose **Connect**. A confirmed connection shows **Sony camera connected**; an error or absent camera is not a successful connection. The simulator remains a separate selection.
3. Compare battery, exposure mode, ISO, shutter, focus, file format and any available aperture against the camera. Try changing one supported value in AstroSony and verify it on the camera and in the readback. **MF** requests manual focus; **AF** requests AF-C. **RAW** and **JPG** request the corresponding camera format. If the camera reports another mode, it is shown rather than presented as a confirmed selection. Controls can be unavailable or read-only depending on the camera, lens and settings. A telescope without an electronic lens may not expose aperture. Turn on live view and verify the displayed scene.
4. In **Save to**, select an available camera-reported destination. AstroSony writes only a user-selected value and confirms it through readback. For **Computer only**, choose a writable local folder; AstroSony remembers it. Capture one image with a confirmed non-BULB shutter speed. The original appears under the local exposure-start date, `YYYY-MM-DD`, with the selected frame type appended to the Sony filename, for example `DSC01288_Light.ARW`. Corresponding RAW/JPEG files share the type and collision suffix. Existing photographs are not reorganized. Files are first received in private application-data staging; incomplete files are retained there for recovery and their path is logged.
5. When no exposure or transfer is active, intentionally unplug USB and verify that AstroSony reports disconnection. Reconnect the same camera and cable; the application should rediscover the same device and reconnect. Verify that reported settings refresh and live view resumes if it was active. To cancel recovery, use **Cancel reconnect**; an intentional software disconnect must not trigger recovery. If reconnection does not occur, capture the diagnostic log rather than assuming success.
6. Choose **Disconnect** and close the application after transfers finish. If the SDK does not deliver a required terminal callback, AstroSony reports that cleanup is waiting; it cannot safely start another Sony connection until the SDK releases the old one.

For a user-operated timed BULB test on the A7 IV:

1. Set the Still/Movie/S&Q dial to **Still** and the exposure mode to **M**. Use **Mechanical Shutter**, turn **Silent Mode** off, select **Single Shooting** drive and disable the camera's own interval shooting. Sony lists electronic shutter, continuous and bracket drive modes, and interval shooting as incompatible with BULB; silent mode locks the camera to electronic shutter. See Sony's [BULB shooting](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000640135.html) and [Silent Mode](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000649021.html) guides.
2. Select **BULB** on the camera or in AstroSony and set a short duration in seconds. The SDK 2.02 compatibility table does not list the internal BULB timer setting for ILCE-7M4; if a successful properties read omits it, AstroSony permits conventional externally timed BULB on that model. On other cameras, an available internal timer must report **Off**; **On** or an unknown/unavailable state prevents the exposure. AstroSony does not change the camera's timer. Camera prerequisites that cannot be read through the SDK must be checked on the camera.
3. Initiate a short exposure and observe the countdown. Wait for camera completion and any expected computer transfers before starting another. Then try **Stop** on a separate short exposure and inspect the camera's state. A successful SDK release command is not confirmation that the shutter closed; a blocked SDK call can delay the release. An interrupted result remains unknown and is never automatically retried. Avoid disconnecting during the initial exposure test.
4. Check **Long Exposure NR** in the camera's image-quality menu. If enabled, the camera performs noise reduction after an exposure for the same duration as the shutter was open and cannot shoot during that time ([Sony guide](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000656583.html)). AstroSony allows an additional exposure-length period plus its transfer allowance before the BULB capture times out; it does not change this setting or confirm camera-side processing completion.

The selected frame type is fixed when a capture or sequence begins and is appended to computer filenames as `TestImage`, `Light`, `Dark`, `Flat`, `Bias` or `DarkFlat`. Hover over a frame type in the open list for a brief description and capture guidance. Frame types do not rename files on the camera card or apply calibration. The sequence interval begins after the required camera capture notification and/or computer transfers have completed. Stopping, failure, disconnection or an unknown outcome prevents automatic continuation.

**Camera only** uses the camera's **Computer + Camera** recording setting internally. AstroSony receives each image into a private temporary directory, checks the completed transfer and camera status, then removes that temporary copy before advancing. It does not save the copy to the selected capture folder or add it to Recent captures. Files are retained for recovery if the outcome is uncertain. Selecting **Camera only** hides the local-folder controls without discarding the remembered folder.

Sony documents `CrNotify_Captured_Event` as an image saved to camera memory. AstroSony waits for that event, a completed readable computer transfer, and, when reported by the camera, an idle card-writing state. The event carries no capture ID and is not independent readback of a card file; a successful computer transfer also does not prove card contents. Avoid using the camera's physical shutter during AstroSony sequences, and inspect the card when a result is uncertain. Use Single Shooting drive with the camera's own interval shooting off. Missing, full or unrecordable cards can prevent capture; check the camera's display.

The user reports successful physical MF and AF-C capture; AF-S and other modes did not confirm focus. The interface therefore offers MF and AF-C only. For verification with the revised controls, use a lens switched to AF and a well-lit, high-contrast subject, take a short AF capture, then switch the lens to MF and repeat. Check **AF w/ Shutter** and the camera's release-priority settings if the camera does not take a photograph; AstroSony does not change those settings or silently switch to MF.

## Image inspection and focusing

When live view is inactive, the latest transferred image is shown if a JPEG or supported embedded RAW preview is available. **Recent captures** opens a session-only thumbnail strip; selecting an image does not stop an active acquisition sequence. **Latest image** returns to the newest capture. The viewer automatically fits images to the available area, and the image scale selector applies a percentage of that fitted size. Drag a magnified image to pan. Scaling is a software display operation and does not change the camera, exposure or original files. The crosshair stays centered in the viewer and is not saved in photographs.

Expand **Histogram** to inspect the tonal distribution of the displayed live view or embedded preview. It represents display-encoded image data, not linear RAW sensor data. The A7 IV supports peaking on the camera itself, but Sony's SDK compatibility table does not expose its peaking settings for that model. **Focus peaking** therefore applies an optional software edge overlay to live view. Neither the overlay nor image scaling changes a camera setting; no focusing control moves focus or initiates autofocus. See Sony's [Peaking Display](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000655327.html) guide.

The SDK lists live-view quality levels of Low (640 pixels wide) and High (1024 pixels wide), with height determined by aspect ratio. AstroSony automatically requests High when supported and retries when the property becomes available; no quality selector is shown. The user reports High quality, a 1024 × 680 source and approximately 9 delivered FPS on the A7 IV with a 10 FPS polling target. The SDK JPEG is decoded at its source dimensions; AstroSony does not recompress or downsample it before display scaling. The log records the actual decoded source resolution and measured application-delivered rate, which can be lower than the camera stream rate. Mouse-wheel scrolling over sidebar settings scrolls the sidebar rather than changing the value; opened lists can still scroll. The viewer's wheel scaling remains separate.

The SDK is configured with its documented automatic naming. A reported reconnect nevertheless restarted computer-only SDK-provided names. If a computer-only numeric name repeats or falls behind existing captures, AstroSony reserves the next persistent host number for that destination; a forward-moving SDK name is retained. Diagnostics distinguish the SDK transfer stem from any host-generated stem. A new empty destination cannot reveal the camera's unknown original counter. Check the camera's [File Number setting](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000656912.html) and consider **Series**; whether that changes host-transfer naming still requires testing. Collision protection prevents overwrites.

Open **Diagnostic log** in the application or retrieve `%LOCALAPPDATA%\AstroSony\AstroSony\astrosony.log`. Enable **Verbose SDK diagnostics** there when routine property callbacks and successful reads are needed. Errors remain logged without verbose mode. If the test fails, record the camera model and firmware, Windows version, USB mode, driver status, steps, the exact error and relevant log entries. Logs can contain camera model and diagnostic details; review them before sharing.

See [ARCHITECTURE](ARCHITECTURE.md), [ROADMAP](ROADMAP.md), [DESIGN](DESIGN.md), and [KNOWN_ISSUES](KNOWN_ISSUES.md) for project status and direction.
