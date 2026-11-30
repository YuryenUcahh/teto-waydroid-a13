#!/usr/bin/env bash
# Build both host-side libraries that this project compiles from source.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$(cd "$here/.." && pwd)/build}

"$here/build-shim.sh" "$out"
"$here/build-vkstub.sh" "$out"

echo
echo "Host libraries are in: $out"
