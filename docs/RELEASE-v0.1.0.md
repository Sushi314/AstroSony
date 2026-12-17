# AstroSony v0.1.0

AstroSony v0.1.0 is the first verified cross-platform source milestone. The Windows application and Sony A7 IV workflows were physically tested during development. Debian 13 amd64 compilation, automated tests, bundled-runtime installation, non-root startup and package upgrade were verified under WSL2; native Debian camera operation and desktop-menu launch remain to be verified on the Astroberry computer.

The Debian amd64 package is self-contained and includes the Sony runtime, transport libraries, third-party notices and source archives supplied with the SDK. The Windows x64 artifact is a portable runtime bundle containing the deployed Qt and Sony runtime files. SDK binaries are release artifacts only and remain outside the Git source tree.

The release does not add full RAW sensor processing, FITS export, image stretching, telescope control, INDI integration or additional themes. The simulator and fake-SDK tests are software verification and are not substitutes for camera testing.
