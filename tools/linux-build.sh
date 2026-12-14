#!/bin/sh
# Configure and build on Linux. The optional second argument may be the Sony
# distribution root (including SimpleCli.zip) or an extracted SimpleCli root.
set -eu

case ${1:-Release} in
    Debug|Release) configuration=${1:-Release} ;;
    *) printf 'Usage: %s [Debug|Release] [Sony-SimpleCli-root]\n' "$0" >&2; exit 2 ;;
esac
if [ "$#" -gt 2 ]; then
    printf 'Usage: %s [Debug|Release] [Sony-SimpleCli-root]\n' "$0" >&2
    exit 2
fi
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir=${ASTROSONY_BUILD_DIR:-"$project_dir/build-linux-$configuration"}
if [ "$#" -ge 2 ]; then
    sdk_input=$2
    if [ -f "$sdk_input/SimpleCli.zip" ]; then
        cmake -S "$project_dir" -B "$build_dir" \
            -DCMAKE_BUILD_TYPE="$configuration" \
            -DASTROSONY_SONY_DISTRIBUTION_ROOT="$sdk_input" \
            -DASTROSONY_SONY_SDK_ROOT="" \
            -DASTROSONY_ENABLE_DEBIAN_PACKAGE=ON
    else
        cmake -S "$project_dir" -B "$build_dir" \
            -DCMAKE_BUILD_TYPE="$configuration" \
            -DASTROSONY_SONY_DISTRIBUTION_ROOT="" \
            -DASTROSONY_SONY_SDK_ROOT="$sdk_input" \
            -DASTROSONY_ENABLE_DEBIAN_PACKAGE=ON
    fi
else
    # CMake retains the previously configured SDK location. A fresh directory
    # without an SDK builds the simulator and does not generate a package.
    cmake -S "$project_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE="$configuration"
fi
cmake --build "$build_dir" --parallel "${ASTROSONY_BUILD_JOBS:-2}"
