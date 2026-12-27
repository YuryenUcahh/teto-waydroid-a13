# Building and packaging

This project ships prebuilt Teto binaries and adds the pieces Android 13 is
missing. Only **two small host libraries are compiled from source**; the Teto
binaries are adjusted with in-place ELF patches.

## What is built vs. what is prebuilt

| Artifact | Origin |
| --- | --- |
| `libberberis_arm64.so` (shim) | built here from `src/nbpoke-a13.c` |
| `libvk2.so` | built here from `src/vkstub-a13.c` |
| `libberberis_arm64_real.so` | Teto binary, `DT_NEEDED` and SHA-512 code patched |
| `libberberis_exec_region.so` | Teto binary, unchanged |
| `libberberis_proxy_*.so` | Teto binaries, `DT_NEEDED` patched |
| `libcxx.so` | host libc++, SONAME patched |
| `arm64/*.so`, `linker64`, `app_process64`, `ld.config.arm64.txt` | Teto guest files; `linker64` gets the TLS patch |

Teto itself is built with the Android platform build system; see the upstream
repository (<https://github.com/denialwm/teto>). This document covers the
Android 13 adaptation, not a full Teto build.

## Requirements

* Linux x86_64 host (the shim and stubs are x86_64 shared objects)
* `gcc`, `binutils` (`readelf`), `python3`
* `zip` (only when producing the release archive)
* the Teto binaries for the Android 17 guest (from an upstream release/build)

## 1) Build the host libraries

```bash
make check
# or individually:
tools/build-shim.sh    build
tools/build-vkstub.sh  build
```

Output:

* `build/libberberis_arm64.so` — RegisterNatives shim
* `build/libvk2.so` — Vulkan 1.4 stubs

The shim is built with `-nostdlib`. bionic resolves `malloc`, `memcpy`,
`dlopen` and `__android_log_print` through a library's `DT_NEEDED` list, so
the build links against empty stub libraries that only carry the SONAMEs
`liblog.so`, `libc.so` and `libdl.so`.

Both build scripts run `readelf` checks and fail if an expected symbol or
`DT_NEEDED` entry is missing.

## 2) Patch the Teto binaries

`tools/patch-elf.py` rewrites `DT_NEEDED` / `DT_SONAME` strings in place.
Replacements must have the same byte length as the original, which is why the
names were chosen carefully:

| Original | Replacement | Length |
| --- | --- | --- |
| `libc++.so` | `libcxx.so` | 9 |
| `libc++.so` | `libvk2.so` | 9 |

### 2.1 Host libc++ → `libcxx.so`

```bash
tools/patch-elf.py path/to/host/libc++.so build/libcxx.so \
    --soname libc++.so=libcxx.so
```

Teto needs a newer libc++ than Android 13 ships. The compatible host libc++
is installed under its own SONAME so it cannot clash with the system
`libc++.so`.

### 2.2 Real Teto

The real Teto must keep the SONAME `libberberis_arm64.so` (proxy libraries
reference that name), while the shim takes the filename
`libberberis_arm64.so`. Therefore the real binary is installed as
`libberberis_arm64_real.so`. Its first change is the libc++ dependency (the
second is the SHA-512 fix in step 2.4):

```bash
cp path/to/teto/libberberis_arm64.so build/libberberis_arm64_real.so
tools/patch-elf.py build/libberberis_arm64_real.so build/libberberis_arm64_real.so \
    --needed libc++.so=libcxx.so
```

> Do **not** change the real Teto's SONAME. If you do, proxies will resolve
> `libberberis_arm64.so` to the shim instead of the real Teto, and Teto's
> internal symbols will be missing.

### 2.3 Proxy libraries

Each proxy references the Vulkan 1.4 entry points of the guest
`libvulkan.so`. Point the proxy's libc++ dependency at the stub library
instead; the libc++ symbols still resolve through the real Teto's own
`libcxx.so` dependency:

```bash
for f in path/to/teto/libberberis_proxy_*.so; do
    cp "$f" "build/$(basename "$f")"
    tools/patch-elf.py "build/$(basename "$f")" "build/$(basename "$f")" \
        --needed libc++.so=libvk2.so
done
```

`--list` prints the current entries if you want to confirm them first:

```bash
tools/patch-elf.py --list build/libberberis_proxy_libvulkan.so
```

### 2.4 SHA-512 instructions

Teto computes the ARM64 instructions `SHA512H` and `SHA512H2` from the wrong
register halves, so SHA-384/SHA-512 results are wrong. Fix the file from
step 2.2 in place:

```bash
tools/patch-sha512.py build/libberberis_arm64_real.so build/libberberis_arm64_real.so
```

The tool replaces machine code, so it accepts only the exact Teto binary
shipped in this bundle (checked by SHA-256). With any other Teto build, fix
`Sha512` in Teto's `interpreter/arm64/interpreter.h` and rebuild instead.

## 3) Patch the guest linker (TLS offsets)

The Android 17 guest `linker64` expects the A17 bionic TCB/TLS layout. On the
Android 13 host the same fields sit 8 bytes lower, so five bytes are patched:

| File offset | Before | After | Meaning |
| --- | --- | --- | --- |
| `0x4ce8d` | `#0x308` | `#0x300` | `__dl___errno` |
| `0x4cea5` | `#776` | `#768` | `__dl___set_errno_internal` |
| `0x75029` | `#248` | `#240` | `__dl___loader_dlerror` |
| `0x7502d` | `#248` | `#240` | `__dl___loader_dlerror` |
| `0x99c81` | `#768` | `#760` | `__dl___libc_init_main_thread_late` |

These offsets are specific to the tested LineageOS 20 `linker64`. A different
build will almost certainly need different offsets; always re-check the
bytes before patching.

## 4) Assemble the release tree

```
teto-a13/
├── system/
│   ├── bin/arm64/{linker64,app_process64}
│   ├── etc/ld.config.arm64.txt
│   └── lib64/
│       ├── libberberis_arm64.so          (shim, from step 1)
│       ├── libberberis_arm64_real.so     (patched, steps 2.2 and 2.4)
│       ├── libberberis_exec_region.so
│       ├── libberberis_proxy_*.so        (patched, step 2.3)
│       ├── libcxx.so                     (patched, step 2.1)
│       ├── libvk2.so                     (from step 1)
│       └── arm64/*.so                    (43 guest libraries)
├── README.md
├── BUILDING.md
├── src/
├── tools/
├── waydroid_base.prop.snippet
├── waydroid.cfg.snippet
├── LICENSE.teto
├── NOTICE
└── SHA256SUMS
```

File modes: `linker64` and `app_process64` are `0755`; everything else is
`0644` and owned by `root:root` after installation.

## 5) Package

```bash
( cd teto-a13 && find . -type f ! -name SHA256SUMS -print0 \
    | sort -z | xargs -0 sha256sum > SHA256SUMS )
zip -q -r -9 teto-a13-files.zip teto-a13
sha256sum teto-a13-files.zip
```

## 6) Verify

```bash
# shim: exports the native bridge interface, needs liblog, carries the stubs
readelf --dyn-syms -W build/libberberis_arm64.so | grep NativeBridgeItf
readelf -d build/libberberis_arm64.so | grep 'NEEDED.*liblog\.so'

# stub library: 16 Vulkan symbols, SONAME libvk2.so
readelf -d build/libvk2.so | grep SONAME
readelf --dyn-syms -W build/libvk2.so | grep -c vk

# patches landed
readelf -d build/libberberis_arm64_real.so | grep 'NEEDED.*libcxx\.so'
readelf -d build/libberberis_proxy_libc.so | grep 'NEEDED.*libvk2\.so'
readelf -d build/libcxx.so | grep 'SONAME.*libcxx\.so'
```

Runtime check (after installing on Waydroid):

```bash
adb shell logcat -d -s nbpoke
```

## Continuous integration

`.github/workflows/build.yml` builds both host libraries on every push and
uploads them as artifacts. The workflow only covers the compiled pieces; the
Teto binaries and the ELF patches need a Teto checkout and are applied by
hand (or by the release script you keep next to this repository).
