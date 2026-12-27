# Manual installation on Waydroid Android 13

This guide installs Teto 16.0.0 on an existing **Waydroid Android 13**
(LineageOS 20) image. Nothing here needs to be compiled: the release archive
already contains every binary. Build instructions are in
[BUILDING.md](BUILDING.md).

## Archive layout

The release archive extracts to a `teto-a13/` directory:

| In archive | Target (overlay) | Description |
| --- | --- | --- |
| `system/lib64/libberberis_arm64.so` | `/system/lib64/` | RegisterNatives shim (A13) |
| `system/lib64/libberberis_arm64_real.so` | `/system/lib64/` | Real Teto, SHA-512 fix applied |
| `system/lib64/libberberis_exec_region.so` | `/system/lib64/` | Teto exec region |
| `system/lib64/libberberis_proxy_*.so` | `/system/lib64/` | 21 host proxy libraries |
| `system/lib64/libcxx.so` | `/system/lib64/` | Host libc++ needed by Teto (SONAME `libcxx.so`) |
| `system/lib64/libvk2.so` | `/system/lib64/` | Vulkan 1.4 stub library for the proxies |
| `system/lib64/arm64/*.so` | `/system/lib64/arm64/` | 43 guest (ARM64) libraries |
| `system/bin/arm64/linker64` | `/system/bin/arm64/` | Guest linker patched for A13 bionic TLS offsets |
| `system/bin/arm64/app_process64` | `/system/bin/arm64/` | Guest app_process |
| `system/etc/ld.config.arm64.txt` | `/system/etc/` | Guest linker configuration |
| `BUILDING.md`, `src/`, `tools/` | — | Build instructions and sources (not needed to install) |
| `waydroid_base.prop.snippet` | — | Ready-to-use key list for `waydroid_base.prop` |
| `waydroid.cfg.snippet` | — | Ready-to-use key list for `waydroid.cfg` `[properties]` |
| `SHA256SUMS` | — | File integrity list |
| `LICENSE.teto`, `NOTICE` | — | Teto Apache-2.0 license and notice |

## Requirements

* Waydroid **Android 13** (LineageOS 20) image (`/var/lib/waydroid`)
* root (`sudo`)
* This package is **not** needed on Android 14+; those versions have native
  support.

## 0) Verify integrity

```bash
cd teto-a13
sha256sum -c SHA256SUMS
cd ..
```

## 1) Stop Waydroid and take a backup

```bash
waydroid session stop 2>/dev/null || true
sudo systemctl stop waydroid-container.service

sudo cp -a /var/lib/waydroid/overlay            /var/lib/waydroid/overlay.bak-teto
sudo cp -a /var/lib/waydroid/waydroid_base.prop /var/lib/waydroid/waydroid_base.prop.bak-teto
sudo cp -a /var/lib/waydroid/waydroid.cfg       /var/lib/waydroid/waydroid.cfg.bak-teto
```

## 2) Remove leftovers from the previous native bridge (houdini/ndk)

```bash
O=/var/lib/waydroid/overlay
sudo rm -rf "$O/system/lib64/arm64" "$O/system/bin/arm64"
sudo rm -rf "$O/system/lib64/libhoudini.so" "$O/system/lib64/libnb.so" \
            "$O/system/lib64/libndk_translation.so" "$O/system/lib/libnb.so" \
            "$O/system/lib/arm" "$O/system/bin/arm" \
            "$O/system/bin/houdini" "$O/system/bin/houdini64" \
            "$O/system/etc/init/houdini.rc" \
            "$O/system/etc/init/ndk_translation.rc" \
            "$O/system/etc/binfmt_misc" "$O/system/etc/ld.config.arm64.txt"
sudo rm -f "$O/system/lib64"/libberberis_proxy_*.so
```

## 3) Copy the files

```bash
O=/var/lib/waydroid/overlay
sudo mkdir -p "$O/system/lib64" "$O/system/lib64/arm64" \
              "$O/system/bin/arm64" "$O/system/etc"
sudo cp -a teto-a13/system/. "$O/system/"
sudo chown -R root:root "$O/system/lib64/arm64" "$O/system/bin/arm64" \
     "$O/system/lib64"/libberberis_*.so "$O/system/lib64/libcxx.so" \
     "$O/system/lib64/libvk2.so" \
     "$O/system/etc/ld.config.arm64.txt"
```

## 4) Update the properties

The following lines **must** be present in
`/var/lib/waydroid/waydroid_base.prop` (replace old values if they exist,
otherwise append them). A ready-made copy is in
`waydroid_base.prop.snippet`:

```properties
ro.enable.native.bridge.exec64=0
ro.product.cpu.abilist=x86_64,arm64-v8a,x86
ro.product.cpu.abilist32=x86
ro.product.cpu.abilist64=x86_64,arm64-v8a
ro.dalvik.vm.native.bridge=libberberis_arm64.so
ro.enable.native.bridge.exec=0
ro.dalvik.vm.isa.arm64=x86_64
ro.berberis.flags=android-mmap-noreserve
```

The same keys must also be present in the `[properties]` section of
`/var/lib/waydroid/waydroid.cfg`, using ` = ` as the separator
(`waydroid.cfg.snippet`). For example:

```ini
[properties]
ro.enable.native.bridge.exec64 = 0
ro.product.cpu.abilist = x86_64,arm64-v8a,x86
ro.product.cpu.abilist32 = x86
ro.product.cpu.abilist64 = x86_64,arm64-v8a
ro.dalvik.vm.native.bridge = libberberis_arm64.so
ro.enable.native.bridge.exec = 0
ro.dalvik.vm.isa.arm64 = x86_64
ro.berberis.flags = android-mmap-noreserve
```

**Remove** any `ro.dalvik.vm.isa.arm` line. Make sure `mount_overlays = True`
is set in `waydroid.cfg`; `suspend_action = none` is recommended to avoid
suspend-related hangs.

## 5) Restart

```bash
sudo systemctl start waydroid-container.service
waydroid session start
```

## Verification

```bash
adb shell logcat -d -s nbpoke
```

Expected output:

```
nbpoke  : shim ready, Teto version 8
nbpoke  : initialize called
berberis: Initialized Berberis (aarch64)
nbpoke  : JNI table found ...
nbpoke  : patched table count: 3
nbpoke  : RegisterNatives hook installed
```

Open an ARM64 app (e.g. VLC). Libraries that rely solely on
`RegisterNatives`, such as `libmla.so`, should load and no `SIGSEGV` should
occur.

Games that use Vulkan (e.g. Brawl Stars) should also start. If the Vulkan 1.4
stubs are ever reached, a single line is logged:

```
nbpoke  : Vulkan 1.4 entry point <name> is not available on this host
```

This is expected and harmless; it only means the game asked for an API
version the Android 13 host cannot provide.

## Reverting

```bash
waydroid session stop 2>/dev/null || true
sudo systemctl stop waydroid-container.service
sudo rm -rf /var/lib/waydroid/overlay
sudo mv /var/lib/waydroid/overlay.bak-teto /var/lib/waydroid/overlay
sudo mv /var/lib/waydroid/waydroid_base.prop.bak-teto /var/lib/waydroid/waydroid_base.prop
sudo mv /var/lib/waydroid/waydroid.cfg.bak-teto /var/lib/waydroid/waydroid.cfg
sudo systemctl start waydroid-container.service
waydroid session start
```

## Notes

* Do not rename `libberberis_arm64.so` or `libberberis_arm64_real.so`; the
  shim looks for the real library under that name.
* Do not rename `libcxx.so` or `libvk2.so`; the binaries reference those
  names through `DT_NEEDED`.
* User data is not compatible between Android 13 and Android 17; use a
  separate data directory when switching images.
* Verified on Fedora 45, Waydroid Android 13 (LineageOS 20), AMD RX 6700 XT,
  with VLC 3.7.2, Subway Surfers and Brawl Stars.
