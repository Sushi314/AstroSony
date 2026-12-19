# AstroSony for Ekos

The Debian 13 amd64 development package includes the independent `indi_astrosony` CCD driver, the standalone application, the private Sony runtime and the INDI registration file. Use a normal desktop account. The standalone application does not need to run. The first supported profile is one USB Sony A7 IV (ILCE-7M4). Other models and ambiguous multi-camera setups are rejected.

## First Astroberry test

1. Close KStars and disconnect the standalone camera. On Astroberry OS 3.2 with INDI 2.2.1, run `sudo apt install ./astrosony_0.2.0+VERSION.astroberry_amd64.deb` using the actual filename. Cancel if APT proposes changing the installed INDI stack. Reconnect USB after installation. KStars and a configured solver with suitable index files are needed for alignment.
2. Record your camera settings. Select **Remote Shooting (PC Remote)**, **M**, **Single Shooting**, full-frame **RAW** at full resolution and manual focus for the telescope. Use mechanical shutter with Silent Mode and camera interval shooting off for BULB. Verify release without a lens is permitted for a telescope. See [Sony remote shooting](https://helpguide.sony.net/ilc/2110/v1/en/contents/TP1000656591.html).
3. In KStars open **Ekos**, edit a local equipment profile, choose **AstroSony** as the CCD/camera and retain your existing mount and guider selections. Start the profile and connect. Select AstroSony in the primary optical train with the EdgeHD 8 and the actual effective focal length, including any reducer. Do not also open this camera using another driver.
4. In Capture take a single 2 s preview. Verify a FITS image and the reported ISO, then check focus on a star field. In **Align** choose the same train, a 2–5 s exposure and solver action **Nothing**. Select **Capture & Solve**. Check coordinates, orientation and pixel scale before allowing sync or motion. See the [KStars Align handbook](https://kstars-docs.kde.org/en/user_manual/ekos-align.html).
5. Once idle, disconnect normally before closing Ekos. Confirm the camera's destination and restore your settings. If anything fails, save the INDI Control Panel messages, Ekos capture/alignment log, camera mode and requested exposure. Report whether a FITS image arrived separately from whether a solution was found.

## Operation and limits

- Ekos owns sequencing, file saving, guiding, alignment and mount control. The driver accepts one exposure at a time. It reads camera-supported ISO, format and shutter choices. Exact standard durations take priority. Other whole seconds use timed BULB only when available, with the backend's 1–86400 second bounds and camera checks. Unsupported fractions are rejected. Frame type is a FITS label. Cover the telescope yourself for dark or bias frames.
- The driver requests computer transfer independently of standalone preferences. It prefers computer-only and can use dual recording when needed. Disconnect normally while idle to allow a changed recording destination to be restored. Check settings after interruptions. ISO, format and shutter selections made in Ekos can remain on the camera.
- The two programs reserve the same camera identity during connection and USB recovery. After cable loss the backend retries only that identity. Interrupted exposures never restart automatically. Aborting requests shutter release. An uncertain result can cause a session reset and require reconnection. A cancelled operation cannot undo a photograph already taken.
- Use **Ekos → Capture** to run a job with an explicit local output directory and filename template. Check for a received-image count and a saved path in Ekos. The INDI Control Panel's **Expose** button requests a frame without creating a save job. Enable image transfer in the client. A green exposure indicator alone cannot confirm display or saving.
- Find retained originals under `${XDG_DATA_HOME:-$HOME/.local/share}/indi_astrosony/capture-staging/YYYY-MM-DD/`. The date is local to the start of the exposure. The driver verifies the transfer and renames the original before decoding. **INDI retained original** in the [driver log](#driver-checks) gives its full path. If renaming fails, the driver logs the reason and uses the verified file in its temporary directory.
- Sony may restart temporary names at `DSC00001.ARW`. The driver keeps an advancing SDK number and otherwise continues from the highest number reserved or found in this recovery folder, including older per-exposure directories. For example, after `DSC01295_Light.ARW` a repeated `DSC00001.ARW` for a Dark frame becomes `DSC01296_Dark.ARW`. Light, Bias, Dark and Flat share one counter across dates, formats and driver restarts. Existing photos stay in place. Separate standalone destinations have their own counters. Ekos controls FITS filenames.
- The driver builds FITS in memory and submits a `CCD1` BLOB before completing `CCD_EXPOSURE`. INDI has no end-to-end acknowledgment of receipt or saving by Ekos. Allow disk space for both originals and FITS. After verifying the saved images and stopping the driver, archive or remove only the recovery copies you have checked.
- Full-size ARW becomes an unsigned 16-bit, top-down RGGB FITS mosaic. The tested A7 IV file has a 7040 × 4688 stored raster and a 7028 × 4688 LibRaw active area. Masked margins are excluded. Pixel pitch is approximately 5.12 µm, estimated from Sony's [sensor width](https://www.sony.com/electronics/support/e-mount-body-ilce-7-series/ilce-7m4/specifications) and [full-size still resolution](https://electronics.sony.com/imaging/interchangeable-lens-cameras/all-interchangeable-lens-cameras/p/ilce7m4). No black subtraction, white balance, gamma or demosaic is applied. JPEG requires 3:2 L (7008 × 4672) and yields rendered 8-bit RGB planes without a Bayer tag. Other geometries fail explicitly.
- DATE-OBS is the UTC host shutter request. EXPTIME uses ARW exposure metadata when available, otherwise the requested seconds. ISO comes from ARW metadata or numeric camera readback. These timestamps do not independently measure the mechanical shutter. No cooling, temperature, selectable binning or subframing is advertised.

## Driver checks

Close Ekos and the standalone application. Connect one ILCE-7M4 in USB PC Remote mode. Run `indiserver -v -r 0 indi_astrosony` as your desktop user. This disables driver restarts for this session so the first failure remains visible. In a second terminal request a connection.

```sh
indi_setprop -v 'AstroSony.CONNECTION.CONNECT=On'
tail -n 50 -f "${XDG_STATE_HOME:-$HOME/.local/state}/indi_astrosony/driver.log"
```

The log also works when Ekos starts the driver. It records UTC timestamps, an executable SHA-256 prefix, Qt dispatch, connection commands, Sony SDK results, callback generations, errors and the initial readback. It rotates at 1 MiB with one previous file. The driver also writes diagnostics to stderr. Review paths before sharing.

Expect `CONNECTION request CONNECT`, USB discovery, `Sony Connect()`, `Sony OnConnected`, `CONNECTION Ok CONNECT=On` and `CCD settings published`. The initial switch definition and a successful command submission alone do not establish a connection. If there is no request in the log, check the running driver build and which server the client contacted. A busy-camera alert means another client must release the device first.

After the result, stop tail with Ctrl+C. Check the state and disconnect.

```sh
indi_getprop 'AstroSony.CONNECTION._STATE' 'AstroSony.CONNECTION.CONNECT'
indi_setprop 'AstroSony.CONNECTION.DISCONNECT=On'
```

Wait for disconnection and stop the server before starting Ekos. Registration lives in `/usr/share/indi/indi_astrosony.xml`. See [Debian setup](../DEBIAN13.md) for USB permissions.

If Ekos reports a driver crash, record whether it happened before Connect, during connection or at shutdown. Save the Ekos INDI log and run the following on the affected system. The last command requires systemd to have recorded a core dump.

```sh
dpkg-query -W astrosony libindi1 indi-bin kstars-bleeding
ldd -r /usr/lib/astrosony/indi_astrosony
coredumpctl info /usr/lib/astrosony/indi_astrosony
```

If a dump and GDB are available, run `coredumpctl debug /usr/lib/astrosony/indi_astrosony`, then `thread apply all bt` at the GDB prompt. Share the stack trace and package versions after removing personal paths. Keep the core file private.
