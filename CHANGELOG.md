# Changelog

## Unreleased

- Located Qt 6.8.3 MSVC x64 and configured CMake. The user reported successful Debug and Release builds, Qt deployment, and 2/2 passing CTest tests in both configurations. The agent independently reproduced both builds and test results after receiving build execution approval.
- Added Windows runtime deployment, a Release launcher, a reusable development prompt, focused interface refinements and a GUI workflow test. After layout adjustments, the agent built Debug and Release and passed 2/2 tests in each; the Release simulator was launched, connected and captured a synthetic preview. Rendered views were reviewed at 1920×1080 and 1366×768, and the launcher was tested against the updated `build/Release` executable without Qt on PATH.
- Began Phase 1: established project requirements, architecture, design guidance and development documentation.
- Inspected the local Windows toolchain and located a Sony Camera Remote SDK 2.02.00 Windows x64 package with sample applications. Physical camera support is not yet implemented or verified.
- Added a simulated backend with discovery, connection, ISO selection, battery status, timed capture and cancellation. Captures provide synthetic in-memory previews, not RAW images.
- Initial configuration could not find Qt; installation of the local Qt kit resolved dependency discovery.
