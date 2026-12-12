# Changelog

## Unreleased

- Added date-based capture destinations with private staging and collision-safe paired filenames, timed BULB with a camera-timer-off gate, a transfer-gated intervalometer, and asynchronous embedded RAW previews with viewer navigation. These new acquisition features require physical verification; ongoing build and test results are recorded in [TESTING](TESTING.md).
- The user reports that the previous build successfully connected to an A7 IV, adjusted properties, captured and transferred original ARW files, and automatically reconnected USB. The updated acquisition build passed 11/11 tests in each of Debug and Release; simulator-only Debug passed 7/7. New acquisition behavior remains unverified on physical hardware.
- Added application-managed Sony USB reconnection, cancellation, callback generation checks and bounded status reporting, plus camera-reported property choices and readback, battery, live view, single capture and original-file transfer. The preceding Windows SDK-enabled build passed 7/7 CTest tests in Debug (12.52 s) and Release (12.84 s).
- Began Sony SDK 2.02.00 Windows USB integration with optional local SDK configuration, worker-thread discovery and callback-confirmed connection/disconnection, and asynchronous SDK shutdown. The user subsequently discovered and connected an A7 IV; an intentionally unplugged USB cable exposed failed automatic and manual reconnection in the earlier build.
- SDK-enabled Debug and Release builds passed 3/3 CTest tests each, including a fake-SDK lifecycle test. A simulator-only Release build passed 2/2. The simulator interface was reviewed at 1920×1080 and 1366×768; simulated duration uses seconds and dropdown indicators are clearer. See [TESTING](TESTING.md).

- Located Qt 6.8.3 MSVC x64 and configured CMake. The user reported successful Debug and Release builds, Qt deployment, and 2/2 passing CTest tests in both configurations. The agent independently reproduced both builds and test results after receiving build execution approval.
- Added Windows runtime deployment, a Release launcher, a reusable development prompt, focused interface refinements and a GUI workflow test. After layout adjustments, the agent built Debug and Release and passed 2/2 tests in each; the Release simulator was launched, connected and captured a synthetic preview. Rendered views were reviewed at 1920×1080 and 1366×768, and the launcher was tested against the updated `build/Release` executable without Qt on PATH.
- Began Phase 1: established project requirements, architecture, design guidance and development documentation.
- Inspected the local Windows toolchain and located a Sony Camera Remote SDK 2.02.00 Windows x64 package with sample applications; physical camera behavior had not yet been tested at that point.
- Added a simulated backend with discovery, connection, ISO selection, battery status, timed capture and cancellation. Captures provide synthetic in-memory previews, not RAW images.
- Initial configuration could not find Qt; installation of the local Qt kit resolved dependency discovery.
