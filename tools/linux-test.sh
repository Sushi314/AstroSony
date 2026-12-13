#!/bin/sh
# Run automated tests only; physical hardware testing is explicitly opt-in.
set -eu

case ${1:-Release} in
    Debug|Release) configuration=${1:-Release} ;;
    *) printf 'Usage: %s [Debug|Release]\n' "$0" >&2; exit 2 ;;
esac
if [ "$#" -gt 1 ]; then
    printf 'Usage: %s [Debug|Release]\n' "$0" >&2
    exit 2
fi
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir=${ASTROSONY_BUILD_DIR:-"$project_dir/build-linux-$configuration"}
export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-offscreen}
ctest --test-dir "$build_dir" --output-on-failure
