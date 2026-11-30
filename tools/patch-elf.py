#!/usr/bin/env python3
"""Rewrite DT_NEEDED / DT_SONAME strings inside an ELF64 shared object.

The Android 13 adaptation needs two in-place edits that a normal linker run
cannot express without rebuilding Teto:

  * the real Teto binary must ask for ``libcxx.so`` instead of ``libc++.so``
    (the host libc++ shipped for A13 is installed under that name);
  * every generated proxy library must ask for ``libvk2.so`` instead of
    ``libc++.so`` (libvk2.so supplies the Vulkan 1.4 stubs the proxies
    reference, while the libc++ symbols still resolve through the real Teto).

Both replacements have the same byte length as the original string, so the
dynamic string table can be patched in place. This tool does exactly that and
fails loudly if a requested replacement is not found.

Usage::

    patch-elf.py INPUT OUTPUT --needed libc++.so=libcxx.so
    patch-elf.py INPUT OUTPUT --soname libc++.so=libcxx.so
    patch-elf.py INPUT OUTPUT --needed a.so=b.so --needed c.so=d.so

``--needed`` and ``--soname`` may be repeated. Use ``--list`` to print the
current entries without modifying anything (OUTPUT is then ignored and may be
``-``).

Only little-endian ELF64 is supported, which covers every host-side object in
this bundle (x86_64). Guest ARM64 libraries are not touched by this tool.
"""

import argparse
import struct
import sys

PT_LOAD = 1
PT_DYNAMIC = 2
DT_NULL = 0
DT_NEEDED = 1
DT_STRTAB = 5
DT_SONAME = 14


class ElfError(Exception):
    pass


def load(path):
    with open(path, "rb") as f:
        data = bytearray(f.read())
    if data[:4] != b"\x7fELF":
        raise ElfError(f"{path}: not an ELF file")
    if data[4] != 2:
        raise ElfError(f"{path}: only ELF64 is supported")
    if data[5] != 1:
        raise ElfError(f"{path}: only little-endian is supported")
    return data


def dynamic_info(data, path):
    e_phoff = struct.unpack_from("<Q", data, 0x20)[0]
    e_phentsize = struct.unpack_from("<H", data, 0x36)[0]
    e_phnum = struct.unpack_from("<H", data, 0x38)[0]
    if e_phentsize != 56:
        raise ElfError(f"{path}: unexpected program header size {e_phentsize}")

    segments = []
    dynamic = None
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, _flags, p_offset, p_vaddr, _paddr, p_filesz, _memsz, _align = (
            struct.unpack_from("<IIQQQQQQ", data, off)
        )
        if p_type == PT_LOAD:
            segments.append((p_offset, p_vaddr, p_filesz))
        elif p_type == PT_DYNAMIC:
            dynamic = (p_offset, p_filesz)

    if dynamic is None:
        raise ElfError(f"{path}: no PT_DYNAMIC segment")

    def vaddr_to_offset(addr):
        for p_offset, p_vaddr, p_filesz in segments:
            if p_vaddr <= addr < p_vaddr + p_filesz:
                return p_offset + (addr - p_vaddr)
        raise ElfError(f"{path}: cannot map vaddr {addr:#x} to a file offset")

    dyn_off, dyn_size = dynamic
    entries = []
    strtab = None
    for j in range(0, dyn_size, 16):
        tag, val = struct.unpack_from("<QQ", data, dyn_off + j)
        if tag == DT_NULL:
            break
        entries.append((tag, val))
        if tag == DT_STRTAB:
            strtab = vaddr_to_offset(val)
    if strtab is None:
        raise ElfError(f"{path}: no DT_STRTAB")
    return entries, strtab


def read_string(data, offset, path):
    end = data.find(b"\x00", offset)
    if end < 0:
        raise ElfError(f"{path}: unterminated dynamic string at {offset:#x}")
    return bytes(data[offset:end])


def parse_replacement(spec):
    if "=" not in spec:
        raise argparse.ArgumentTypeError(f"expected OLD=NEW, got {spec!r}")
    old, new = spec.split("=", 1)
    if not old or not new:
        raise argparse.ArgumentTypeError(f"empty side in {spec!r}")
    old_b, new_b = old.encode(), new.encode()
    if len(old_b) != len(new_b):
        raise argparse.ArgumentTypeError(
            f"{spec!r}: replacement must have the same length "
            f"({len(old_b)} != {len(new_b)})"
        )
    if b"\x00" in new_b:
        raise argparse.ArgumentTypeError(f"{spec!r}: NUL byte in new string")
    return old_b, new_b


def main(argv):
    ap = argparse.ArgumentParser(
        description="Patch DT_NEEDED/DT_SONAME strings in an ELF64 object in place."
    )
    ap.add_argument("input")
    ap.add_argument("output", nargs="?", default=None,
                    help="output path (required unless --list is used)")
    ap.add_argument("--needed", action="append", default=[], type=parse_replacement,
                    metavar="OLD=NEW", help="replace a DT_NEEDED entry")
    ap.add_argument("--soname", action="append", default=[], type=parse_replacement,
                    metavar="OLD=NEW", help="replace the DT_SONAME entry")
    ap.add_argument("--list", action="store_true",
                    help="print current DT_NEEDED/DT_SONAME entries and exit")
    args = ap.parse_args(argv)

    data = load(args.input)
    entries, strtab = dynamic_info(data, args.input)

    if args.list:
        for tag, val in entries:
            if tag == DT_NEEDED:
                print(f"NEEDED {read_string(data, strtab + val, args.input).decode()}")
            elif tag == DT_SONAME:
                print(f"SONAME {read_string(data, strtab + val, args.input).decode()}")
        return 0

    if not args.output:
        ap.error("OUTPUT is required unless --list is used")

    wanted = [(DT_NEEDED, old, new) for old, new in args.needed]
    wanted += [(DT_SONAME, old, new) for old, new in args.soname]
    if not wanted:
        ap.error("nothing to do: pass --needed and/or --soname")

    done = [0] * len(wanted)
    for tag, val in entries:
        for idx, (want_tag, old, new) in enumerate(wanted):
            if tag != want_tag:
                continue
            pos = strtab + val
            if read_string(data, pos, args.input) == old:
                data[pos:pos + len(new)] = new
                done[idx] += 1

    failed = False
    for (want_tag, old, new), count in zip(wanted, done):
        kind = "DT_NEEDED" if want_tag == DT_NEEDED else "DT_SONAME"
        if count == 0:
            print(f"error: {args.input}: {kind} {old.decode()!r} not found",
                  file=sys.stderr)
            failed = True
        else:
            print(f"{kind} {old.decode()} -> {new.decode()} ({count})")
    if failed:
        return 1

    with open(args.output, "wb") as f:
        f.write(data)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except ElfError as exc:
        print(f"error: {exc}", file=sys.stderr)
        sys.exit(1)
