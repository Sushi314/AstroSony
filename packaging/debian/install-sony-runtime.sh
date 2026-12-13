#!/bin/sh
# Run explicitly as root using the locally licensed, extracted SimpleCli SDK.
# These Sony files are not part of the Debian package and remain after removal.
set -eu
if [ "$(id -u)" -ne 0 ] || [ "$#" -ne 1 ]; then
    printf 'Usage: sudo %s /path/to/extracted/SimpleCli\n' "$0" >&2
    exit 2
fi
runtime=$1/external/crsdk
destination=/usr/lib/astrosony
for file in libCr_Core.so libmonitor_protocol.so libmonitor_protocol_pf.so \
    CrAdapter/libCr_PTP_USB.so CrAdapter/libusb-1.0.so \
    CrAdapter/libCr_PTP_IP.so CrAdapter/libssh2.so; do
    if [ ! -f "$runtime/$file" ]; then
        printf 'Missing Sony SDK runtime file: %s\n' "$runtime/$file" >&2
        exit 1
    fi
    if [ -e "$destination/$file" ] && ! cmp -s "$runtime/$file" "$destination/$file"; then
        printf 'Existing different runtime file: %s\nRemove or back it up explicitly before continuing.\n' "$destination/$file" >&2
        exit 1
    fi
done
for file in libCr_Core.so libmonitor_protocol.so libmonitor_protocol_pf.so \
    CrAdapter/libCr_PTP_USB.so CrAdapter/libusb-1.0.so \
    CrAdapter/libCr_PTP_IP.so CrAdapter/libssh2.so; do
    install -D -m 0644 "$runtime/$file" "$destination/$file"
done
printf 'Installed the locally supplied Sony runtime in %s.\n' "$destination"
