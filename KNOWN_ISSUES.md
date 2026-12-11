# Known issues and limitations

- The local Sony package is Windows x64. Sony's API reference identifies checked Linux x64 and ARM environments, but Debian 13, Pi 5 and Astroberry are not among those listed. Matching Linux SDK binaries and actual target testing are still needed.
- The Sony backend and physical camera functionality are not implemented or physically verified. Simulator results do not verify the A7 IV.
- Simulated captures are synthetic in-memory PGM previews; they do not create files or represent RAW transfers.
- CMake configuration failed because Qt 6 was not found. The application and simulator tests have not been compiled or run, and no rendered screenshot is available. Locate or install a compatible Qt kit and repeat configuration, build, tests and UI review.
- Real image decoding is not implemented.
- Cross-platform builds, camera behavior, long-exposure safety and scientific image processing remain unverified. Most acquisition and imaging assistance features are planned.
