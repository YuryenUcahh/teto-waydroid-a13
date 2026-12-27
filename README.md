# Teto for Waydroid Android 13

A self-contained bundle that runs **Teto 16.0.0** (ARM64 → x86_64 native
bridge) on **Waydroid Android 13** (LineageOS 20) while keeping the existing
Android 13 image. No image rebuild and no Android 14+ upgrade is required.

Android 13 is missing two things that Teto needs:

* its ART has no `NativeBridgeGetTrampolineForFunctionPointer`, so ARM64
  function pointers registered through `RegisterNatives` are stored raw and
  crash the process;
* its host `libvulkan.so` stops at Vulkan 1.2/1.3, while the guest Android 17
  `libvulkan.so` exports the Vulkan 1.4 entry points that Teto's generated
  proxy libraries reference.

This bundle fills both gaps with two small host libraries plus a few
same-length ELF patches:

| Piece | Purpose |
| --- | --- |
| `libberberis_arm64.so` (shim) | loads the real Teto, inherits its `NativeBridgeItf`, and hooks the JNI `RegisterNatives` table in ART to wrap guest pointers |
| `libvk2.so` | supplies no-op stubs for the 16 Vulkan 1.4 functions that the Android 13 host `libvulkan.so` lacks, so proxy libraries load |
| `libcxx.so` | host libc++ that Teto links against, installed under its own SONAME |
| patched `libberberis_arm64_real.so` | corrects the `SHA512H`/`SHA512H2` instructions, see [SHA-512 fix](#sha-512-fix) |
| patched `linker64` | guest linker adjusted for the Android 13 bionic TLS layout |
| `abilist32=x86` | keeps the 32-bit zygote of the Android 13 image working |

## Quick start

1. Download [`dist/teto-a13-files.zip`](dist/teto-a13-files.zip).
2. Verify it:

   ```bash
   unzip teto-a13-files.zip
   cd teto-a13
   sha256sum -c SHA256SUMS
   ```

3. Follow **[INSTALL.md](INSTALL.md)**. There is no installer script: the
   archive contains files and a step-by-step guide.

## Build from source

Only the shim and the Vulkan stub library are compiled; the Teto binaries are
patched in place with `tools/patch-elf.py`. See **[BUILDING.md](BUILDING.md)**.

```bash
make check            # builds build/libberberis_arm64.so and build/libvk2.so
tools/patch-elf.py --list some-teto-lib.so
```

## Tested

| Test | Result |
| --- | --- |
| Android 13 boot with the shim | `sys.boot_completed=1` |
| ART JNI tables patched | 3 tables (`CheckJNI`, `JNI<false>`, `JNI<true>`) |
| VLC 3.7.2 (`arm64-v8a`) | starts; `libmla.so` loads, no `SIGSEGV` |
| Subway Surfers (`com.kiloo.subwaysurf`) | playable, no `SIGSEGV` |
| Brawl Stars (`com.supercell.brawlstars`) | starts and renders through Vulkan/Impeller, playable |
| Crash buffer after the tests | empty |

Test host: Fedora 45, KDE Plasma 6.8 (Wayland), AMD RX 6700 XT, Waydroid
Android 13 (LineageOS 20, vanilla).

## How it works

1. **RegisterNatives shim.** The real Teto lives in
   `libberberis_arm64_real.so`. The shim loads it, takes over its
   `NativeBridgeItf`, then finds `libart.so` with `dl_iterate_phdr` and
   replaces the `RegisterNatives` entry of the three JNI dispatch tables.
   Guest function pointers are converted to host trampolines with Teto's
   `getTrampolineForFunctionPointer` before ART sees them.
2. **Host libc++.** Teto is built against a newer libc++ than the one in
   Android 13, so a compatible host `libc++` is installed as `libcxx.so`
   (SONAME patched) and Teto's `DT_NEEDED` is pointed at it.
3. **Vulkan 1.4 stubs.** Each proxy's `DT_NEEDED libc++.so` is rewritten to
   `libvk2.so` (same string length). `libvk2.so` exports the 16 missing
   Vulkan 1.4 functions; `VkResult` stubs return
   `VK_ERROR_FEATURE_NOT_PRESENT`, void stubs do nothing. The host loader
   cannot advertise Vulkan 1.4 anyway, so games fall back to a supported
   version.
4. **Guest linker TLS.** The Android 17 guest `linker64` expects the A17
   bionic TCB/TLS layout. Five bytes are patched so the same binary works on
   the Android 13 host.

## SHA-512 fix

This fork differs from the original v1.0.0 bundle in one installed file,
`system/lib64/libberberis_arm64_real.so`. Teto computed the ARM64
instructions `SHA512H` and `SHA512H2` from the wrong register halves, so
every SHA-384/SHA-512 hash made with them was wrong. That can break TLS
connections in apps that bundle their own OpenSSL.

The patched code was run on an x86-64 host against 26 reference hashes: the
original got 0 right, the patched version all 26. It also resolves the
"network connection is unstable" error in Octopath Traveler SEA
(`com.netease.octopath.sea`): with the patch, the game connects (tested on a
Steam Deck, Waydroid Android 13).

## Limitations

* **Android 13 only.** Android 14+ provides the required ART API natively and
  must not use the shim.
* The `linker64` byte offsets are specific to the tested LineageOS 20 image.
  Re-verify them if you use a different build.
* Vulkan 1.4 is not actually available on the host; the stubs only prevent
  loader failures. A game that strictly requires Vulkan 1.4 features will
  still not get them.
* User data (`~/.local/share/waydroid/data`) is not compatible between
  Android 13 and Android 17; use a separate data directory when switching
  images.
* This project ships Teto binaries and patches them; it does not reimplement
  Teto.

## Repository layout

```
.
├── README.md          this file
├── INSTALL.md         manual installation guide
├── BUILDING.md        how the host libraries are built and patched
├── LICENSE            Apache License 2.0
├── NOTICE             upstream attribution
├── Makefile           build helper
├── src/
│   ├── nbpoke-a13.c   RegisterNatives shim + Vulkan stubs
│   └── vkstub-a13.c   libvk2.so source
├── tools/
│   ├── build-shim.sh
│   ├── build-vkstub.sh
│   ├── build-all.sh
│   ├── patch-elf.py   DT_NEEDED/DT_SONAME patcher
│   └── patch-sha512.py  SHA512H/SHA512H2 fix for the Teto binary
├── dist/              release archive (manual install)
└── .github/workflows/ CI that builds and verifies the host libraries
```

## License

Teto is licensed under the Apache License 2.0; the full text is in
[LICENSE](LICENSE) and the upstream attribution is in [NOTICE](NOTICE).
The Android 13 adaptation files in this repository are released under the
same license.

Teto upstream: <https://github.com/denialwm/teto>

This project is not affiliated with Waydroid, Google, LineageOS or Supercell.
All trademarks belong to their respective owners.
