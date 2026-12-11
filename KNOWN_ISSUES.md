# Known issues and limitations

- The local Sony package is Windows x64. Sony's API reference identifies checked Linux x64 and ARM environments, but Debian 13, Pi 5 and Astroberry are not among those listed. Matching Linux SDK binaries and actual target testing are still needed.
- The Sony backend and physical camera functionality are not implemented or physically verified. Simulator results do not verify the A7 IV.
- Simulated captures are synthetic in-memory PGM previews; they do not create files or represent RAW transfers.
- Qt 6.8.2 compatibility has not been tested. The application requires a compatible MSVC runtime in addition to the deployed Qt runtime.
- Real image decoding is not implemented.
- Cross-platform builds, camera behavior, long-exposure safety and scientific image processing remain unverified. Most acquisition and imaging assistance features are planned.
