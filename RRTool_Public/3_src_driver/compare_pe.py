import re, struct

paths = {
    "old": r"C:\Users\ronyx\Desktop\RRTool\RRTool_Public\3_src_driver\driver.sys",
    "new": r"C:\Users\ronyx\Downloads\77777\RRDriver_new\driver_new.sys",
}

for tag, path in paths.items():
    d = open(path, "rb").read()
    e = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, e + 6)[0]
    optsize = struct.unpack_from("<H", d, e + 20)[0]
    opt = e + 24
    magic = struct.unpack_from("<H", d, opt)[0]
    print(f"\n=== {tag}: {len(d)} bytes, magic={magic:#x}, sections={nsec}")
    secs = opt + optsize
    for i in range(nsec):
        o = secs + i * 40
        name = d[o:o + 8].rstrip(b"\0").decode("latin1")
        vs, va, rs, rp = struct.unpack_from("<IIII", d, o + 8)
        print(f"  {name:10} VS={vs:8d} VA={va:08x} RS={rs:8d} RP={rp:8d}")

    wide = set()
    for m in re.finditer(rb"(?:[\x20-\x7e]\x00){5,}", d):
        s = m.group().decode("utf-16le", "ignore")
        if any(c.isalpha() for c in s):
            wide.add(s)
    print("  wide strings:", len(wide))
    for s in sorted(wide)[:25]:
        print("    W:", s)

    narrow = set()
    for m in re.finditer(rb"[ -~]{6,}", d):
        s = m.group().decode("ascii", "ignore")
        if any(c.isalpha() for c in s):
            narrow.add(s)
    print("  ascii strings:", len(narrow))
    for s in sorted(narrow)[:25]:
        print("    A:", s)
