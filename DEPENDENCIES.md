# Dependencies and local environment

Initial inspection found Visual Studio Community 2022 17.10.4 with MSVC toolset 14.40.33807 (compiler 19.40.33812), bundled CMake 3.28.3 and Git 2.44.0.1. CMake and MSVC were not on the ordinary PATH. Qt 6.8.3 MSVC 2022 x64 is installed locally at `C:/Qt/6.8.3/msvc2022_64`; its CMake package, `moc`, `qtpaths` and `windeployqt` were located. The SDK-enabled Release build and tests also passed with Debian's Qt 6.8.2 under WSL2.

Standalone ARW viewing uses the image's embedded JPEG preview and Qt's image decoding. Full-resolution LibRaw and CFITSIO handling is limited to the INDI driver and its tests.

Install Qt 6 for MSVC 2022 x64 from a distribution and under a license appropriate to the project, including Qt Widgets and Qt Test. Select a matching x64 compiler kit and point `CMAKE_PREFIX_PATH` at its Qt installation. Confirm the exact Qt version, licensing and supported compiler/OS combination before treating it as a release baseline. The project development prompt initializes Visual Studio, CMake, CTest and Qt without hardcoding a kit path in shared source; see [README](README.md). The deployed application also requires a compatible MSVC runtime; Qt deployment does not bundle it.

The Sony SDK 2.02.00 Windows and Linux x86-64 distributions contain `SimpleCli.zip` with sample source, headers and platform-specific SDK libraries. The Linux build accepts the SDK distribution directory, extracts its sample archive into the build directory, and uses its supplied third-party notices when preparing the Debian package. SDK files and runtime copies stay outside Git. For this development build the Linux runtime, sources and notices were recovered from the approved local v0.1.0 Debian package and used with matching 2.02.00 cross-platform headers.

Linux driver development requires libraw-dev, libcfitsio-dev and matching INDI headers, runtime and server. The default Astroberry 3.2 target uses INDI 2.2.1 from libindi1 and indi-bin. The separately selected stock Debian 13 target uses INDI 1.9.9 from libindidriver1 and indi-bin. See [DEBIAN13](DEBIAN13.md) for staging and [licensing](LICENSES.md) for redistribution considerations.

The RemoteCli README specifies Visual Studio 2022 or later, v143, Windows SDK 10.0 or later, CMake 3.21.7 or later, and Visual C++ 2015–2022 x64 Redistributable 14.44 or later. Windows SDK 10.0.22621.0 is installed locally; the redistributable version has not been verified. These are the sample package's requirements, not proof of tested AstroSony compatibility. Sony's environment instructions say a Windows USB device driver is required; its installation has not been verified.

The 2.02.00 API reference lists the ILCE-7M4 among supported products. Its OS compatibility page identifies checked environments: Windows 11 64-bit; Ubuntu 22.04 and 24.04 LTS on 64-bit PCs; ARM64 on Raspberry Pi 4 with Debian 12 and specified Jetson systems; and ARMv7 on Raspberry Pi 2 with Raspbian 12. It cautions that satisfying conditions does not guarantee all environments. Debian 13, Pi 5 and Astroberry are not listed in that checked-environment table. Actual camera testing remains required on Linux.

Qt and Sony SDK licenses and deployment obligations must be assessed for the actual versions and distribution model; see [LICENSES](LICENSES.md).
