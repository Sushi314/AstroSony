# Debian 13 development

This branch prepares the existing AstroSony codebase for Debian 13 amd64. It has **not yet been built, launched or tested on Linux**: the development machine has no installed WSL distribution or Linux Sony SDK package. There is no verified Debian package or Linux executable yet. Sony's SDK 2.02 reference lists Ubuntu 22.04 and 24.04 as its checked Linux x86-64 environments; it does not list Debian 13 amd64.

## Set up Debian

On Windows, open PowerShell as Administrator and run:

```powershell
wsl --install -d Debian
```

Restart if requested, launch Debian and complete its user setup. Check `wsl --list --verbose` in PowerShell: the distribution should use WSL version 2. In Debian, run `cat /etc/os-release` and `uname -m`; proceed with this milestone only with Debian 13 (`trixie`) and `x86_64`. The installed Store distribution's release must be checked; the command alone does not guarantee Debian 13. If it is not Debian 13, obtain a trusted Debian 13 root filesystem and follow [Microsoft's WSL import instructions](https://learn.microsoft.com/windows/wsl/use-custom-distro); do not upgrade or remove an existing distribution without a backup and an explicit decision.

On Debian 13, install distribution packages:

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build git qt6-base-dev qt6-base-dev-tools libgl-dev libusb-1.0-0 usbutils
```

Debian's [qt6-base-dev package](https://packages.debian.org/trixie/qt6-base-dev) is based on Qt 6.8.2. Sony's Linux SDK is separately licensed: obtain the 2.02.00 Linux x86-64 package from [Sony's Camera Remote SDK page](https://support.d-imaging.sony.co.jp/app/sdk/en/index.html) under Sony's terms, extract its `SimpleCli` directory outside the Git repository, and retain the supplied license information. Do not use the Windows SDK DLLs on Linux.

## Build and test

From the repository root, with no Sony SDK, build the simulator:

```sh
./tools/linux-build.sh Debug
./tools/linux-test.sh Debug
./tools/linux-build.sh Release
./tools/linux-test.sh Release
```

To build with the locally obtained Linux SDK, pass the extracted SimpleCli root as the second argument to each build command:

```sh
./tools/linux-build.sh Debug "$HOME/path-to-linux-sdk/SimpleCli"
./tools/linux-test.sh Debug
./tools/linux-build.sh Release "$HOME/path-to-linux-sdk/SimpleCli"
./tools/linux-test.sh Release
```

The expected SDK root contains `app/CRSDK/CameraRemote_SDK.h`, a linkable Linux `Cr_Core` library in `external/crsdk` and the `external/crsdk/CrAdapter` directory. Check those names against the actual Linux package; only the Windows package is available here. The build copies the locally supplied runtime into its ignored build directory, following Sony's sample layout; it does not grant redistribution rights. The scripts use `build-linux-Debug` and `build-linux-Release` by default. Set `ASTROSONY_BUILD_DIR` to select another build directory and `ASTROSONY_BUILD_JOBS` to change parallelism. Omitting the SDK argument explicitly configures a simulator-only build.

Tests default to Qt's offscreen platform. A passing offscreen run does not verify XFCE rendering; launch `./build-linux-Release/AstroSony` from an actual Debian desktop session to review the interface. The real-SDK hardware utility is explicitly invoked and is not registered with CTest; see [TESTING](TESTING.md) for authorization and capture-budget rules.

## Sony SDK and USB checks

Before investigating AstroSony-specific discovery, build Sony's unmodified `SimpleCli` sample with the matching Linux SDK and check that its `connect` example initializes and enumerates the camera. The sample also attempts a connection and sets its SDK save path; it does not by itself prove AstroSony acquisition works. Run it only under the applicable hardware authorization. Review the Linux package's own README and license first. Example, substituting the extracted SDK root:

```sh
cmake -S "$HOME/path-to-linux-sdk/SimpleCli" -B "$HOME/astrosony-sony-sample"
cmake --build "$HOME/astrosony-sony-sample" --target connect --parallel 2
cd "$HOME/astrosony-sony-sample"
./connect
```

Record the result and use `ldd ./connect`, `ldd ./AstroSony` in the appropriate build directory, and the SDK's instructions to investigate missing shared libraries. The build-local `$ORIGIN` and `CrAdapter` layout is modeled on Sony's sample but has not been verified with the Linux SDK. Do not install or redistribute proprietary libraries without confirming Sony's license. Debian package creation, dependency declarations and an application-menu launcher are deferred until a real Linux build and launch can be verified.

Use a non-root account for the application. With the camera in its remote USB mode, check its ID with `lsusb`; the Windows A7 IV test reported Sony VID `054c` and PID `0da7`, but the Linux device and selected mode must be confirmed. If the same ID is shown, the following narrowly scoped udev rule is a starting point for a local graphical session; adjust only after verifying the device and the Linux SDK's instructions:

```udev
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="054c", ATTR{idProduct}=="0da7", TAG+="uaccess"
```

An administrator can install this as `/etc/udev/rules.d/70-astrosony-a7iv.rules`, reload rules with `sudo udevadm control --reload-rules`, and reconnect the camera. Check access as the normal user and consult the local udev/logind setup if it does not grant access; do not run AstroSony as root or make all USB devices world-writable. This rule and `uaccess` behavior remain untested here, including under WSL.

If discovery fails after permissions are correct, check whether gPhoto2, a GVfs camera importer or an INDI process has opened the same device. Stop or release only the conflicting client for the test; do not globally disable services. SDK setup may also describe USB bulk-buffer requirements; do not change system-wide settings without first measuring and documenting the need.

## WSL USB passthrough

WSL2 USB access requires the separate [usbipd-win workflow](https://learn.microsoft.com/en-us/windows/wsl/connect-usb); it has not been tested with this camera. With a WSL2 shell open, install usbipd-win according to Microsoft's instructions. In an elevated PowerShell use `usbipd list` and `usbipd bind --busid <busid>` for the confirmed camera, then use `usbipd attach --wsl --busid <busid>` and check `lsusb` inside Debian. Windows cannot use the device while it is attached to WSL. Detach it with `usbipd detach --busid <busid>` when finished. A WSL result is not native Debian hardware verification.

Native Debian testing must separately cover discovery, connection, automatic reconnection, property controls, MF and AF capture, live view, standard and timed BULB captures, all three destinations, filename continuity, temporary-file cleanup, RAW/JPEG transfer and shutdown. Follow the physical-test limits and restoration requirements in [AGENTS](AGENTS.md) and [TESTING](TESTING.md).
