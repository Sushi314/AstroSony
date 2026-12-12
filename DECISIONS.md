# Decisions

- **C++20, Qt 6 Widgets and CMake:** native cross-platform foundation selected by project requirements. Specific Qt release remains to be validated against installed toolchains and target platforms.
- **Backend boundary and simulator:** keep camera control independent from the GUI and develop workflows without hardware. Simulator outcomes are explicitly distinguished from physical results.
- **One dark workspace:** prioritize the image viewer and compact controls, with diagnostics on demand. Do not introduce alternate themes or complex docking without a workflow benefit.
- **Optional locally supplied Sony SDK:** isolate the SDK behind the backend, require an explicit CMake SDK path, and keep proprietary files out of Git. The user reports successful A7 IV connection and acquisition tests; SDK distribution terms remain to be reviewed.
- **Focused acquisition:** keep embedded RAW previews without a RAW-processing or FITS conversion dependency. Image inspection is a camera operation aid, not an image-processing suite.
