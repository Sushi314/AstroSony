# Decisions

- **C++20, Qt 6 Widgets and CMake:** native cross-platform foundation selected by project requirements. Specific Qt release remains to be validated against installed toolchains and target platforms.
- **Backend boundary and simulator:** keep camera control independent from the GUI and develop workflows without hardware. Simulator outcomes are explicitly distinguished from physical results.
- **One dark workspace:** prioritize the image viewer and compact controls, with diagnostics on demand. Do not introduce alternate themes or complex docking without a workflow benefit.
- **Defer Sony integration and imaging libraries:** first establish the foundation; verify SDK documentation, platform binaries and redistribution terms before using them. Add LibRaw and CFITSIO only when needed.
