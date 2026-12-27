#!/usr/bin/env python3
"""Fix the SHA512H / SHA512H2 instructions in the prebuilt Teto library.

Teto's interpreter (interpreter/arm64/interpreter.h, Sha512) reads the wrong
register halves for these two ARM64 instructions, so every SHA-384/SHA-512
hash computed with them is wrong. Apps that bundle their own OpenSSL or
BoringSSL use them when the CPU features are reported.

This rewrites that one function and its jump table in place. The replacement
is x86-64 machine code, so it only fits the exact binary it was made for: the
input must be libberberis_arm64_real.so from this bundle, after the libcxx.so
DT_NEEDED patch (BUILDING.md, step 2.2). Input and output are both checked by
SHA-256 and nothing is written on a mismatch.

Usage::

    patch-sha512.py INPUT OUTPUT
"""

import base64
import hashlib
import struct
import sys

SHA256_BEFORE = "574998811309753e7e610260cb4749d1bc9899d85b044b0402e4e6487f5446b6"
SHA256_AFTER = "2b3e86c28df63191047eea24ea967eba7707b6c3a0e32e2b80a93f9f05e571ed"

TABLE_OFFSET = 0x3A500
TABLE = struct.pack("<4i", 0x1833DD, 0x18342A, 0x183367, 0x1833A3)

CODE_OFFSET = 0x1BD867
CODE = base64.b64decode(
    "SInOSMHOKkgxzkjBzhNIwekGSDHxSAH5TAHBTInWSMHOKkwx1kjBzhNJweoGSTHySY08EkwB"
    "z+niAAAASYnTTIneSMHOB0wx3kjRzknB6wdJMfNJAftIic5Iwc4HSDHOSNHOSMHpB0gx8UiN"
    "PBFMidnpqAAAAEyJzkjBzhdMMc5Iwc4ETDHOSMHODkgB8kmJy00x000hy00x00wB2kkB0EyJ"
    "xkjBzhdMMcZIwc4ETDHGSMHODkkxyU0hwUkxyUwBz+tITInGSMHOBUwxxkjBzgZMMcZIwc4c"
    "SAHyTYnDTTHLTSHBTCHZTDHJSAHKSInWSMHOBUgx1kjBzgZIMdZIwc4cSSHTTTHLTAHfSI0M"
    "N0iJ15CQkJCQkJCQkJCQkA=="
)


def main(argv):
    if len(argv) != 2:
        print("usage: patch-sha512.py INPUT OUTPUT", file=sys.stderr)
        return 2
    with open(argv[0], "rb") as f:
        data = bytearray(f.read())
    digest = hashlib.sha256(data).hexdigest()
    if digest == SHA256_AFTER:
        print(f"error: {argv[0]}: already patched", file=sys.stderr)
        return 1
    if digest != SHA256_BEFORE:
        print(f"error: {argv[0]}: unsupported binary (sha256 {digest})",
              file=sys.stderr)
        return 1
    data[TABLE_OFFSET:TABLE_OFFSET + len(TABLE)] = TABLE
    data[CODE_OFFSET:CODE_OFFSET + len(CODE)] = CODE
    if hashlib.sha256(data).hexdigest() != SHA256_AFTER:
        print("error: patched result has the wrong checksum", file=sys.stderr)
        return 1
    with open(argv[1], "wb") as f:
        f.write(data)
    print("SHA512H/SHA512H2 fixed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
