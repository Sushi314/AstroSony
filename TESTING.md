# Testing

Configure with a compatible Qt 6 installation, build with CMake, and run `ctest --test-dir build -C Debug --output-on-failure` (adjust configuration for the chosen generator). Simulator tests are software tests, not evidence of physical camera compatibility. Inspect warnings, cancellation and object lifetime, and render the interface at practical desktop and laptop sizes. Record the exact environment and results in the changelog or test report.

Initial Windows configuration could not find Qt 6. No source has been compiled, no automated tests run, and no screenshot inspected yet. Simulator test source covers discovery and identification, connection and invalid state handling, property validation, asynchronous preview output, cancellation, disconnection, exposure bounds and overlapping captures; these are coverage intentions until the tests run.

Physical testing is a separate milestone. Before initiating camera captures, bulb exposures or configuration changes through automation, obtain the user's approval. The user can initiate normal operations in the UI. Record camera model, firmware, OS, SDK version, connection type, steps, observed results and relevant diagnostic logs; never infer a successful physical test from simulated behavior. Test safe disconnection and interrupted transfers only when the relevant recovery paths exist.

Linux, ARM64 and Astroberry require actual builds and hardware tests before their support can be claimed. Verify USB permissions and Sony's platform support in the matching SDK distribution.
