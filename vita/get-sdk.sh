#!/bin/sh
# Gets the VitaSDK that the releases are built with, for 64-bit Linux: sh vita/get-sdk.sh FOLDER
# FOLDER must not exist yet. Then: zig build vita -Dvitasdk=FOLDER
#
# The versions are fixed, because src/gl.c depends on how this vitaGL behaves. A newer one has to be tried on a real console first.
# If a download has changed or is gone, this stops.
set -eu
[ $# -eq 1 ] || { echo "sh vita/get-sdk.sh FOLDER" >&2; exit 1; }
mkdir "$1"
cd "$1"

get() { # FOLDER SHA256 ADDRESS
    curl -fsSL --retry 3 -o part.tar.xz "$3"
    echo "$2  part.tar.xz" | sha256sum -c - >/dev/null || { echo "Not the expected file: $3" >&2; exit 1; }
    tar -xJf part.tar.xz -C "$1"
    rm part.tar.xz
    echo "$3"
}

# The tools and the C library, of 2026-12-20
get . 4efcac46b1e5ccbf28fd01995f448a85cab8c03086ba8c05845627282ec93d22 https://github.com/vitasdk/autobuilds/releases/download/sdk-snapshot-20261220.1024.1/vitasdk-core-0.20261220.334-1-x86_64-linux-gnu.pkg.tar.xz

# SDL, and vitaGL with what it needs, of 2026-08-13
from=https://github.com/vitasdk/packages/releases/download/master
get arm-vita-eabi 0e2e18a8286f613016ddc2ae91d4d2747f5a960fb0a33ce384d7d96699199e41 $from/sdl3.tar.xz
get arm-vita-eabi 752bd2974afbcaf471600acd5ca27e480522e3d9bd4f5628c76254ff2a8d8caa $from/vitaGL.tar.xz
get arm-vita-eabi 704af0538cf0bd8b55af33b69e807e903589244460a6797fb85c7ac8553dfd30 $from/vitaShaRK.tar.xz
get arm-vita-eabi ded53f55e59a39b32cc1167d8a00f46b239e9844eb8a65870d3dba2f30fa88ba $from/SceShaccCgExt.tar.xz
get arm-vita-eabi a27601332424dd1e1ba595102a1be9095176b592213d30fec37af3c3510248c0 $from/libmathneon.tar.xz
get arm-vita-eabi afced213d9d308a665ef91809fd728614a92ec31b2fcf61cf1f6a3e98bec4014 $from/taihen.tar.xz
