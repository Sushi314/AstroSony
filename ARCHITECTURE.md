# Architecture

AstroSony separates camera control from Qt Widgets behind a Qt Core backend contract. The simulator produces a timer-driven in-memory synthetic PGM preview, not a RAW file; it exposes simulated ISO choices and battery state. Cancellation and disconnection stop pending timers.

The optional Windows Sony backend currently implements SDK initialization, USB enumeration, model identification and callback-confirmed connection and disconnection. SDK operations run on a dedicated worker; callbacks are handed to that worker, and shutdown waits for disconnection before releasing SDK resources on the initialization thread. If the SDK never reports disconnection, shutdown can remain pending. Property discovery, changes, live view and capture remain planned. The interface never substitutes simulator data for a Sony camera. A user physically verified initial A7 IV discovery and connection; recovery after a deliberate USB unplug failed and remains to be verified.

The application owns presentation, the main workspace and its styling. Camera operations and image decoding that may block belong off the GUI thread. Future components for capture sequencing, transfers, storage, preview decoding, configuration and diagnostics should remain separate as needed; do not add abstraction solely for anticipated features. Scientific originals must be kept intact, and preview transformations are display-only.

The core is intended to be reusable by a future INDI driver, but no INDI integration is implemented. USB is the initial physical transport target; the interface should not prevent later Wi-Fi support. Windows x64, Debian x64 and Linux ARM64 are targets, not verified build or hardware support claims.
