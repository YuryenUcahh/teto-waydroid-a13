#!/usr/bin/env bash
# Build the Android 13 RegisterNatives shim (libberberis_arm64.so).
#
# The shim is a host (x86_64) library loaded by ART's native bridge loader.
# It is built with -nostdlib: malloc/memcpy/log/dlopen are resolved from
# bionic at runtime. bionic only searches a library's DT_NEEDED list, so the
# shim is linked against empty stub libraries that provide the right
# SONAMEs (liblog.so, libc.so, libdl.so).
#
# Requirements: gcc, binutils (readelf), a POSIX shell.
# Output: <out>/libberberis_arm64.so  (default out: ./build)
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
out=${1:-$root/build}
src=$root/src/nbpoke-a13.c

[ -f "$src" ] || { echo "error: missing source: $src" >&2; exit 1; }
command -v gcc >/dev/null || { echo "error: gcc not found" >&2; exit 1; }
command -v readelf >/dev/null || { echo "error: readelf not found" >&2; exit 1; }

mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Empty libraries whose only job is to give the shim the right DT_NEEDED.
printf 'int __nbpoke_stub;\n' > "$tmp/stub.c"
for lib in liblog libc libdl; do
    gcc -shared -fPIC -nostdlib -Wl,-soname,"$lib.so" -o "$tmp/$lib.so" "$tmp/stub.c"
done

gcc -shared -fPIC -O2 -nostdlib -fno-stack-protector \
    -fno-asynchronous-unwind-tables -Wl,--build-id=none \
    -o "$out/libberberis_arm64.so" "$src" \
    -L"$tmp" -Wl,--no-as-needed -l:liblog.so -l:libc.so -l:libdl.so

readelf -d "$out/libberberis_arm64.so" | grep -q 'NEEDED.*liblog\.so' \
    || { echo "error: shim is missing NEEDED liblog.so" >&2; exit 1; }
readelf --dyn-syms -W "$out/libberberis_arm64.so" | grep -q 'NativeBridgeItf' \
    || { echo "error: shim does not export NativeBridgeItf" >&2; exit 1; }
readelf --dyn-syms -W "$out/libberberis_arm64.so" | grep -q 'vkMapMemory2' \
    || { echo "error: shim is missing the Vulkan 1.4 stubs" >&2; exit 1; }

echo "built: $out/libberberis_arm64.so"
