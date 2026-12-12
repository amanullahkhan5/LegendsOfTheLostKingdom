#!/usr/bin/env python3
"""Write a PSP PARAM.SFO for a UMD-style (ISO) game.  usage: make_sfo.py OUT TITLE DISC_ID"""
import struct, sys

def make_sfo(path, title, disc_id):
    entries = [  # (key, type, value)  type 2 = utf8 string, 4 = uint32
        ("BOOTABLE", 4, 1),
        ("CATEGORY", 2, "UG"),
        ("DISC_ID", 2, disc_id),
        ("DISC_NUMBER", 4, 1),
        ("DISC_TOTAL", 4, 1),
        ("DISC_VERSION", 2, "1.00"),
        ("PARENTAL_LEVEL", 4, 1),
        ("PSP_SYSTEM_VER", 2, "6.60"),
        ("REGION", 4, 0x8000),
        ("TITLE", 2, title),
    ]
    entries.sort(key=lambda e: e[0])
    keys = b""; data = b""; table = b""
    for key, typ, val in entries:
        if typ == 2:
            raw = val.encode("utf-8") + b"\0"
            maxlen = 128 if key == "TITLE" else max(8, (len(raw) + 3) // 4 * 4)
            blob = raw.ljust(maxlen, b"\0")
            vlen = len(raw)
        else:
            blob = struct.pack("<I", val); vlen = 4; maxlen = 4
        table += struct.pack("<HBBIII", len(keys), 4, typ, vlen, maxlen, len(data))
        keys += key.encode() + b"\0"
        data += blob
    while len(keys) % 4: keys += b"\0"
    keyofs = 20 + len(table)
    valofs = keyofs + len(keys)
    hdr = struct.pack("<4sIIII", b"\0PSF", 0x101, keyofs, valofs, len(entries))
    with open(path, "wb") as f:
        f.write(hdr + table + keys + data)

if __name__ == "__main__":
    make_sfo(sys.argv[1], sys.argv[2], sys.argv[3])
