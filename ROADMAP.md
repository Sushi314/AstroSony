# Roadmap

1. **Foundation (software verified on Windows):** development environment, modular C++/Qt application, dark design system, simulator, logging, tests and project documentation.
2. **Sony communication:** the optional Windows SDK backend implements USB discovery, connection, properties, live view, original-file transfer and reconnection. The user reports successful A7 IV testing; compatibility remains dependent on the camera and SDK. Check licensing and platform constraints before distribution.
3. **Astronomical capture:** date-based file organization, sequences and externally timed BULB are implemented. The user reports successful three-frame sequences and a 31-second BULB acquisition. Longer BULB exposures and cancellation require further physical verification.
4. **Imaging assistance:** embedded previews, image inspection and a displayed-image histogram support manual camera operation. Scientific processing, FITS conversion and numerical focus measurement are outside the current scope.
5. **Linux (planned):** Debian and ARM64 builds, USB permissions, packaging and physical tests. Check compatibility earlier when environments are available.
6. **Future integration (out of initial scope):** INDI and KStars/Ekos compatibility; possible AstroSony OS.

Do not infer completion from source code alone. Record compilation, automated tests, UI inspection and physical verification independently.
