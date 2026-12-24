#!/usr/bin/env python3
"""Create a tiny newc initramfs containing /init and the basic /dev nodes."""
import os
import stat
import sys
import time


def pad4(buf: bytearray) -> None:
    while len(buf) % 4:
        buf.append(0)


def add_entry(out: bytearray, name: str, mode: int, data: bytes = b"",
              ino: int = 1, nlink: int = 1, rdevmajor: int = 0, rdevminor: int = 0) -> None:
    namebytes = name.encode() + b"\0"
    fields = [
        ino,
        mode,
        0,             # uid
        0,             # gid
        nlink,
        int(time.time()),
        len(data),
        0,             # devmajor
        0,             # devminor
        rdevmajor,
        rdevminor,
        len(namebytes),
        0,             # check
    ]
    hdr = b"070701"
    for f in fields:
        hdr += f"{f:08x}".encode()
    assert len(hdr) == 110
    out += hdr
    out += namebytes
    pad4(out)
    out += data
    pad4(out)


def main() -> None:
    if len(sys.argv) not in (3, 4, 5):
        print(f"usage: {sys.argv[0]} <init-binary> <output.cpio> [vfat-file] [libgcc-file]", file=sys.stderr)
        sys.exit(1)
    init_path, out_path = sys.argv[1], sys.argv[2]
    extra_path = sys.argv[3] if len(sys.argv) >= 4 else None
    libgcc_path = sys.argv[4] if len(sys.argv) >= 5 else None
    with open(init_path, "rb") as f:
        init_data = f.read()
    out = bytearray()
    add_entry(out, "dev", stat.S_IFDIR | 0o755, ino=1, nlink=2)
    add_entry(out, "dev/console", stat.S_IFCHR | 0o600, ino=2,
              rdevmajor=5, rdevminor=1)
    add_entry(out, "dev/null", stat.S_IFCHR | 0o666, ino=3,
              rdevmajor=1, rdevminor=3)
    add_entry(out, "init", stat.S_IFREG | 0o755, init_data, ino=4)
    if extra_path:
        with open(extra_path, "rb") as f:
            extra_data = f.read()
        add_entry(out, "vfat.img", stat.S_IFREG | 0o644, extra_data, ino=5)
    if libgcc_path:
        with open(libgcc_path, "rb") as f:
            libgcc_data = f.read()
        add_entry(out, "libgcc_s.so.1", stat.S_IFREG | 0o644, libgcc_data, ino=6)
    add_entry(out, "TRAILER!!!", 0, ino=0, nlink=1)
    with open(out_path, "wb") as f:
        f.write(out)


if __name__ == "__main__":
    main()
