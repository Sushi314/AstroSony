# Changelog

## Unreleased

- Began Phase 1: established project requirements, architecture, design guidance and development documentation.
- Inspected the local Windows toolchain and located a Sony Camera Remote SDK 2.02.00 Windows x64 package with sample applications. Physical camera support is not yet implemented or verified.
- Added a simulated backend with discovery, connection, ISO selection, battery status, timed capture and cancellation. Captures provide synthetic in-memory previews, not RAW images.
- Initial CMake configuration reached dependency discovery and stopped because Qt 6 was not found. The application, tests and rendered UI remain unverified.
