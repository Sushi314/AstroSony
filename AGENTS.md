# Development instructions

AstroSony is an offline, focused camera-control and astronomical acquisition application. Use C++20, Qt 6 Widgets, CMake, Qt Test and CTest. Keep the camera engine independent of the GUI and expose camera functionality through a backend interface so a future INDI driver can reuse it. Isolate platform-specific code. Do not introduce telemetry, accounts, network requirements, processing suites, observatory control, or other scope unrelated to acquisition.

Reliability and correctness come first. Use RAII and explicit ownership; do not block the GUI with camera communication or decoding. Handle callbacks, cancellation, disconnection and shutdown safely. Discover real camera capabilities instead of assuming a model supports them, and never report an unconfirmed operation as successful. Consult Sony's actual SDK headers, documentation and samples before integrating it. Do not initiate physical captures, bulb exposures or camera configuration changes without the user's approval; actions the user explicitly initiates in the GUI need no extra confirmation unless there is a meaningful risk of data loss or equipment damage.

The simulator must be clearly identified and its results must never be presented as hardware verification. Preserve original RAW data and do not apply photographic processing to scientific data silently. Avoid simulated or placeholder controls that appear to operate real hardware.

Maintain one exceptionally dark, compact, refined workspace with a central image viewer. No theme selector or light theme. Keep diagnostics accessible but not permanently displayed. Update the design system when styling changes.

For each milestone build and run relevant tests, evaluate simulator behavior and UI, consider Windows and Linux/ARM64, and update the project documents. Clearly distinguish planned, implemented, tested, and physically verified work. Do not commit proprietary SDK archives, restricted libraries, credentials or generated binaries. Do not accept third-party license agreements on the user's behalf.
