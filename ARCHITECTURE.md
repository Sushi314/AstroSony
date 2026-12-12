# Architecture

AstroSony separates camera control from Qt Widgets behind a Qt Core backend contract. The simulator produces a timer-driven in-memory synthetic PGM preview, not a RAW file; it exposes simulated ISO choices and battery state. Cancellation and disconnection stop pending timers.

The optional Windows Sony backend implements SDK initialization, USB enumeration, model identification and callback-confirmed connection and disconnection. SDK operations run on a dedicated worker; callbacks are handed to that worker, and shutdown waits for required connection and disconnection callbacks before releasing SDK resources on the initialization thread. Application-managed reconnect searches for the same reported USB identity and rejects stale callbacks. If a required SDK callback never arrives, the application reports stalled cleanup rather than claiming the SDK has finished. Device-ID stability across USB replugging is not guaranteed by the SDK documentation and requires hardware verification.

The backend reads supported camera properties, writable choices and current values from the SDK, submits user-selected supported changes and confirms them through readback. Live-view acquisition and capture/transfer handling run on the Sony worker. Sony transfers first enter an app-private per-capture staging directory. Expected files are verified and copied without overwrite into the selected destination's local exposure-start date directory; paired originals share a collision suffix. Incomplete staging is preserved. Sony's host still-image destination must already be configured by the user.

Timed BULB uses the SDK shutter down/up commands and a monotonic timer only when the camera reports its own BULB timer off. A release request is not independent confirmation of shutter closure, and a blocking SDK call can delay the timer. The sequence controller starts the next frame only after successful transfer finalization and its configured post-transfer delay; failures, interruption and unknown outcomes terminate the sequence without automatic restart.

JPEG and supported TIFF-based RAW embedded JPEG previews are decoded by a dedicated preview thread; the source files are opened read-only. The viewer operates on the decoded preview, not a full-resolution RAW rendering. Unsupported embedded previews report failure without modifying originals.

The interface never substitutes simulator data for a Sony camera. The user reports physically verifying A7 IV connection, property changes, capture, ARW transfer and USB reconnection on the preceding build. The acquisition changes require separate physical verification.

The application owns presentation, the main workspace and its styling. Camera operations and image decoding that may block belong off the GUI thread. Acquisition, storage, preview decoding, configuration and diagnostics should remain separate as needed. Scientific originals must be kept intact, and preview transformations are display-only.

The core is intended to be reusable by a future INDI driver, but no INDI integration is implemented. USB is the initial physical transport target; the interface should not prevent later Wi-Fi support. Windows x64, Debian x64 and Linux ARM64 are targets, not verified build or hardware support claims.
