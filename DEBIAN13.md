# Debian 13 development

The owner reports successful native Astroberry testing of v0.1.0. The v0.2.0 development build adds [AstroSony for Ekos](docs/INDI.md) to the same Debian package. See [testing](TESTING.md) for the Debian 13 WSL2 results and pending native INDI checks. Sony's SDK 2.02 reference lists Ubuntu 22.04 and 24.04 as checked Linux x86-64 environments. It does not list Debian 13 amd64.

## Install AstroSony

On Astroberry OS 3.2 amd64 with INDI 2.2.1, use the package ending in `.astroberry_amd64.deb`. It links to the installed `libindi1` runtime. The separate stock Debian build uses an incompatible INDI ABI. Never accept a plan to remove or replace Astroberry's INDI packages. Substitute the actual filename below.

```sh
sudo apt install ./astrosony_VERSION.astroberry_amd64.deb
```

The package contains the Sony SDK runtime and required transport libraries, their applicable notices, the desktop launcher, icon and a scoped USB rule. APT installs the declared system dependencies. No separate SDK installation, environment variables, development tools or root application session are needed. Start AstroSony from the desktop application menu. Install a newer version using the same command with its new filename; preferences, destinations and photographs are not part of the package. To uninstall, run `sudo apt remove astrosony`.

The USB rule targets the Windows-observed A7 IV USB identifier; its Linux behavior needs physical verification. Reconnect the camera after installation if it was already connected. See the USB checks below if discovery fails.

## Set up Debian

If WSL is not installed on another Windows machine, open PowerShell as Administrator and run:

```powershell
wsl --install -d Debian
```

Restart if requested, launch Debian and complete its user setup. Check `wsl --list --verbose` in PowerShell: the distribution should use WSL version 2. In Debian, run `cat /etc/os-release` and `uname -m`; proceed with this milestone only with Debian 13 (`trixie`) and `x86_64`. The installed Store distribution's release must be checked; the command alone does not guarantee Debian 13. If it is not Debian 13, obtain a trusted Debian 13 root filesystem and follow [Microsoft's WSL import instructions](https://learn.microsoft.com/windows/wsl/use-custom-distro); do not upgrade or remove an existing distribution without a backup and an explicit decision.

The following setup is for **building AstroSony**, not for installing a `.deb`. On Debian 13, install distribution development packages:

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build git qt6-base-dev qt6-base-dev-tools libgl-dev libusb-1.0-0 usbutils unzip libraw-dev libcfitsio-dev
```

Debian's [qt6-base-dev package](https://packages.debian.org/trixie/qt6-base-dev) is based on Qt 6.8.2. Sony's Linux SDK is separately licensed; obtain its Linux x86-64 package from [Sony's Camera Remote SDK page](https://support.d-imaging.sony.co.jp/app/sdk/en/index.html) under Sony's terms and retain the supplied license information. Keep the SDK distribution directory, including `SimpleCli.zip` and `SourceCodeOfOpenSourceSoftware`, outside the Git repository. The build script extracts the sample archive automatically into its build directory. Do not use the Windows SDK DLLs on Linux or commit proprietary SDK files.

## Build and test

The default Linux SDK target is `Astroberry`. It requires the 2.2.1 development headers, `libindidriver.so.2` from Astroberry's `libindi1`, and the matching `indi-bin` for tests. The [live Astroberry repository](https://astroberry.io/install/) has moved beyond 2.2.1. Avoid installing a mismatched development package on the observing computer.

Use a separate build environment with matching packages, or supply `-DASTROSONY_INDI_ROOT=/path/to/staged-root` at CMake configure time. A staged root contains `usr/include/libindi`, the matching `usr/lib/x86_64-linux-gnu/libindi*.so*`, `usr/bin/indiserver` and the target's `var/lib/dpkg` ownership records. The [Astroberry 3.2 image](https://astroberry.io/astroberry-os-3-2/) provides the runtime. Its [upstream hotfix](https://github.com/indilib/indi/releases/tag/v2.2.1.1) still reports version 2.2.1. Configure those sources with `CMAKE_INSTALL_PREFIX=/usr` and stage the CMake `Devel` install component under `DESTDIR` when matching packaged headers are unavailable. Use `-DASTROSONY_INDI_TARGET=Debian` only for stock Debian 13 with Debian's own `libindi-dev` and `indi-bin` 1.9.9. Keep the two build directories separate.

CMake checks the header version and library SONAME, then obtains the runtime dependency from the target's package database. Neither variant bundles INDI. Before delivery, check the packaged driver's `readelf -d` output and run `apt-get -s install ./PACKAGE.deb` against the intended target. Confirm that the plan leaves all installed INDI packages unchanged.

Keep the driver's private `indi-usb/libusb-1.0.so.0` symlink to `../CrAdapter/libusb-1.0.so` together with its executable-relative RPATH. This makes the INDI dependency and Sony USB transport use a single libusb instance during enumeration. The link is scoped to this driver. Leave the system USB library and standalone search path untouched. Check relocations and [USB discovery](TESTING.md#usb-discovery-crash-on-astroberry) when updating INDI or the SDK.

From the repository root, use an incremental Release build for routine development. Set the build directory on the native WSL filesystem to avoid building on a mounted Windows drive:

```sh
export ASTROSONY_BUILD_DIR="$HOME/astrosony-build-release"
./tools/linux-build.sh Release "$HOME/path-to-CrSDK_v2.02.00_20260610a_Linux64PC"
./tools/linux-test.sh Release
```

An SDK-enabled Release build also generates a versioned `.deb` in the build directory. Each package version includes a UTC timestamp so later builds can be installed as upgrades. Omit the second build argument to reuse a previously configured SDK; a fresh build directory without an SDK builds the simulator only. Use a separate native build directory and Debug configuration when needed for debugging:

```sh
export ASTROSONY_BUILD_DIR="$HOME/astrosony-build-debug"
./tools/linux-build.sh Debug "$HOME/path-to-CrSDK_v2.02.00_20260610a_Linux64PC"
./tools/linux-test.sh Debug
```

An already-extracted SDK root containing `app/CRSDK/CameraRemote_SDK.h` and `external/crsdk` is also supported when `ASTROSONY_SONY_OSS_ROOT` points to Sony's `SourceCodeOfOpenSourceSoftware` directory. A locally licensed SDK and its supplied notices are build inputs; proprietary SDK binaries stay outside Git. Sony's supplied libusb source reports the same version as its bundled binary, but exact correspondence has not been established; its supplied libssh2 source reports 1.10.0 while the bundled library reports 1.11.0. Assess source and notice obligations before third-party distribution. Sony's agreement also imposes disclosure and consent requirements on distributors. The scripts use `build-linux-Debug` and `build-linux-Release` under the repository by default. Set `ASTROSONY_BUILD_DIR` to select another build directory and `ASTROSONY_BUILD_JOBS` to change parallelism.

Tests default to Qt's offscreen platform. A passing offscreen run does not verify XFCE rendering; launch `$ASTROSONY_BUILD_DIR/AstroSony` from an actual Debian desktop session to review the interface. The real-SDK hardware utility is explicitly invoked and is not registered with CTest; see [TESTING](TESTING.md) for authorization and capture-budget rules.

## Sony SDK and USB checks

Before investigating AstroSony-specific discovery, build Sony's unmodified `SimpleCli` sample with the matching Linux SDK and check that its `connect` example initializes and enumerates the camera. The sample also attempts a connection and sets its SDK save path; it does not by itself prove AstroSony acquisition works. Run it only under the applicable hardware authorization. Review the Linux package's own README and license first. Example, substituting the extracted SDK root:

```sh
cmake -S "$HOME/path-to-linux-sdk/SimpleCli" -B "$HOME/astrosony-sony-sample"
cmake --build "$HOME/astrosony-sony-sample" --target connect --parallel 2
cd "$HOME/astrosony-sony-sample"
./connect
```

Record the result and use `ldd ./connect`, `ldd ./AstroSony` in the appropriate build directory, and the SDK's instructions to investigate missing shared libraries. The supplied Linux SDK's `Cr_Core` resolved from the build directory under WSL; actual adapter communication remains untested. Sony's sample compiled on Debian WSL but has not yet been run. Do not redistribute proprietary libraries without confirming Sony's license.

Use a non-root account for the application. With the camera in its remote USB mode, check its ID with `lsusb`; the Windows A7 IV test reported Sony VID `054c` and PID `0da7`, but the Linux device and selected mode must be confirmed. If the same ID is shown, the following narrowly scoped udev rule is a starting point for a local graphical session; adjust only after verifying the device and the Linux SDK's instructions:

```udev
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="054c", ATTR{idProduct}=="0da7", TAG+="uaccess"
```

The Debian package installs this rule under `/usr/lib/udev/rules.d/`. If needed, reload rules with `sudo udevadm control --reload-rules` and reconnect the camera. Check access as the normal user and consult the local udev/logind setup if it does not grant access; do not run AstroSony as root or make all USB devices world-writable. This rule and `uaccess` behavior remain untested here, including under WSL.

If discovery fails after permissions are correct, check whether gPhoto2, a GVfs camera importer or an INDI process has opened the same device. Stop or release only the conflicting client for the test; do not globally disable services. SDK setup may also describe USB bulk-buffer requirements; do not change system-wide settings without first measuring and documenting the need.

## WSL USB passthrough

WSL2 USB access requires the separate [usbipd-win workflow](https://learn.microsoft.com/en-us/windows/wsl/connect-usb); it has not been tested with this camera. With a WSL2 shell open, install usbipd-win according to Microsoft's instructions. In an elevated PowerShell use `usbipd list` and `usbipd bind --busid <busid>` for the confirmed camera, then use `usbipd attach --wsl --busid <busid>` and check `lsusb` inside Debian. Windows cannot use the device while it is attached to WSL. Detach it with `usbipd detach --busid <busid>` when finished. A WSL result is not native Debian hardware verification.

Native Debian testing must separately cover discovery, connection, automatic reconnection, property controls, MF and AF capture, live view, standard and timed BULB captures, all three destinations, filename continuity, temporary-file cleanup, RAW/JPEG transfer and shutdown. Follow the physical-test limits and restoration requirements in [AGENTS](AGENTS.md) and [TESTING](TESTING.md).
