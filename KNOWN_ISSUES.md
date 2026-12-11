# Known issues and limitations

- The local Sony package is Windows x64. Sony's API reference identifies checked Linux x64 and ARM environments, but Debian 13, Pi 5 and Astroberry are not among those listed. Matching Linux SDK binaries and actual target testing are still needed.
- The Sony SDK backend implements Windows USB discovery and connection. The user discovered and connected an A7 IV, then intentionally unplugged USB to test recovery; automatic and subsequent manual reconnection failed. Simulator and fake-SDK results do not establish physical recovery behavior.
- Actual Sony camera properties, battery, property changes, live view, exposure and original-file transfer are not implemented. No physical capture or settings change has been attempted.
- Sony shutdown waits for the SDK disconnection callback. Sony's documentation does not guarantee that callback after every asynchronous connection failure. If it never arrives, camera controls or shutdown may remain pending indefinitely. This behavior and recovery need physical testing; collect the diagnostic log if it occurs.
- Simulated captures are synthetic in-memory PGM previews; they do not create files or represent RAW transfers.
- Qt 6.8.2 compatibility has not been tested. The application requires a compatible MSVC runtime in addition to the deployed Qt runtime.
- Real image decoding is not implemented.
- Cross-platform builds, camera behavior, long-exposure safety and scientific image processing remain unverified. Most acquisition and imaging assistance features are planned.
