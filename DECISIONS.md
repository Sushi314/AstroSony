# Decisions

- **C++20, Qt 6 Widgets and CMake:** native cross-platform foundation selected by project requirements. Specific Qt release remains to be validated against installed toolchains and target platforms.
- **Backend boundary and simulator:** keep camera control independent from the GUI and develop workflows without hardware. Simulator outcomes are explicitly distinguished from physical results.
- **One dark workspace:** prioritize the image viewer and compact controls, with diagnostics on demand. Do not introduce alternate themes or complex docking without a workflow benefit.
- **Optional locally supplied Sony SDK:** isolate the SDK behind the backend, require an explicit CMake SDK path, and keep proprietary files out of Git. The first Windows USB milestone implements discovery and callback-confirmed connection; it awaits physical verification. Distribution terms remain to be reviewed. Add LibRaw and CFITSIO only when needed.
