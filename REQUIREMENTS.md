# Requirements

## Scope

An offline, native Sony camera-control and astronomical acquisition application. Initial hardware target: Sony A7 IV over USB. Windows x64, Debian 13 x64, Linux ARM64, Raspberry Pi 4/5 and Astroberry are targets; verify the Sony SDK and Qt availability on each platform before claiming support.

## Foundation

- C++20, Qt 6 Widgets and CMake; automated tests using Qt Test and CTest.
- Camera backend independent of the GUI, including an explicitly identified simulator.
- Responsive, exceptionally dark single workspace; compact controls and accessible diagnostics.
- Robust lifetime, asynchronous operations and shutdown; informative errors without false success.
- Configuration in portable JSON and persistent window/panel preferences when implemented.

## Later acquisition capabilities

Discover cameras and their supported properties; connect and report actual status; control only camera-supported writable properties; provide live view and capture with original-file transfer. Use familiar ISO and aperture notation and photographic shutter fractions or seconds, with a separate seconds duration for BULB. Support manual exposure and focus and cameras without an electronically controlled lens. Sony SDK USB discovery and connection are implemented but await physical testing; physical settings, status, live view, capture and transfer remain planned.

Later work may include safe bulb capture and cancellable sequences, frame types and safe file management, RAW preview, histogram, display-only stretching and practical focus assistance. Protect originals and avoid overwriting files. FITS conversion is optional and must preserve scientific sensor data and metadata without silent photographic adjustments.

These are product requirements, not claims of implementation or physical verification. Stacking, calibration processing, photo editing, mount control, planetarium, guiding, observatory management, accounts and cloud features are excluded. Future INDI integration is outside initial scope.
