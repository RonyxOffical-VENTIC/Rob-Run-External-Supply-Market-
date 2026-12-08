import struct

old = r"C:\Users\ronyx\Desktop\RRTool\RRTool_Public\1_run\driver.sys"
new = r"C:\Users\ronyx\Downloads\77777\RRDriver_new\driver_new.sys"

devtype = 0xD081
fnbase = 0x0DB2
ioctls = [(devtype << 16) | ((fnbase + i) << 2) for i in range(7)]

for tag, path in (("old", old), ("new", new)):
    d = open(path, "rb").read()
    print(f"\n{tag}: {len(d)} bytes")
    for i, c in enumerate(ioctls):
        b = struct.pack("<I", c)
        print(f"  ioctl[{i}] {c:#010x} occurrences={d.count(b)}")

    imports = []
    for m in __import__("re").finditer(rb"[A-Za-z][A-Za-z0-9]{5,}", d):
        s = m.group().decode("ascii")
        if s.startswith(("Io", "Ps", "Mm", "Zw", "Ob", "Rtl", "Ke")) and s not in imports:
            imports.append(s)
    print("  imports:", ", ".join(sorted(imports)))
