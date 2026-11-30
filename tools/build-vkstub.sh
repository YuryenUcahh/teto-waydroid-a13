#!/usr/bin/env bash
# Build libvk2.so, the Vulkan 1.4 stub library for Android 13 hosts.
#
# Teto's generated proxies reference the Vulkan 1.4 entry points that the
# guest (Android 17) libvulkan.so exports. Android 13's host libvulkan.so
# stops at Vulkan 1.2/1.3, so the proxies are re-pointed at libvk2.so
# (same DT_NEEDED string length) and this library supplies no-op stubs.
#
# Requirements: gcc, binutils (readelf).
# Output: <out>/libvk2.so  (default out: ./build)
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
out=${1:-$root/build}
src=$root/src/vkstub-a13.c

[ -f "$src" ] || { echo "error: missing source: $src" >&2; exit 1; }
command -v gcc >/dev/null || { echo "error: gcc not found" >&2; exit 1; }
command -v readelf >/dev/null || { echo "error: readelf not found" >&2; exit 1; }

mkdir -p "$out"
gcc -shared -fPIC -O2 -nostdlib -Wl,--build-id=none \
    -Wl,-soname,libvk2.so -o "$out/libvk2.so" "$src"

readelf -d "$out/libvk2.so" | grep -q 'SONAME.*libvk2\.so' \
    || { echo "error: libvk2.so has the wrong SONAME" >&2; exit 1; }
count=$(readelf --dyn-syms -W "$out/libvk2.so" | grep -cE 'vk(Cmd|Copy|Get|Map|Unmap|Transition)')
[ "$count" -ge 16 ] \
    || { echo "error: expected at least 16 Vulkan stubs, found $count" >&2; exit 1; }

echo "built: $out/libvk2.so ($count Vulkan stubs)"
