#!/bin/sh
# Configure and build on Linux. Optional second argument is the extracted,
# locally licensed Sony SimpleCli root; omit it for a simulator-only build.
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
# Explicitly clear the cached SDK path when no SDK root is requested.
sdk_root=${2:-}
cmake -S "$project_dir" -B "$build_dir" \
    -DCMAKE_BUILD_TYPE="$configuration" \
    -DASTROSONY_SONY_SDK_ROOT="$sdk_root"
cmake --build "$build_dir" --parallel "${ASTROSONY_BUILD_JOBS:-2}"
