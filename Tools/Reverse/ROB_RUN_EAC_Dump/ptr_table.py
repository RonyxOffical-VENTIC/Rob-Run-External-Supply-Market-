import struct
from collections import Counter

path = r"C:\Users\ronyx\Downloads\77777\ROB_RUN_EAC_Dump\EAC_Launcher_decrypted.dll"
data = open(path, "rb").read()
e = struct.unpack_from("<I", data, 0x3C)[0]
nsec = struct.unpack_from("<H", data, e + 6)[0]
optsize = struct.unpack_from("<H", data, e + 20)[0]
opt = e + 24
ib = struct.unpack_from("<Q", data, opt + 24)[0]

secs = []
for i in range(nsec):
    o = opt + optsize + i * 40
    name = data[o:o + 8].rstrip(b"\0").decode("latin1")
    vs, va, rs, rp = struct.unpack_from("<IIII", data, o + 8)
    secs.append((name, va, vs, rp, rs))

d = [s for s in secs if s[0] == ".data"][0]
dva, dend = ib + d[1], ib + d[1] + d[2]

print(".data VA range:", hex(dva), "-", hex(dend))
for s in secs:
    if s[0] == ".data": continue
    base, raw, rawsize = ib + s[1], s[3], s[4]
    hits = []
    for i in range(0, rawsize - 8, 8):  # 8-byte aligned
        v = struct.unpack_from("<Q", data, raw + i)[0]
        if dva <= v < dend:
            hits.append((base + i, v))
    for i in range(0, rawsize - 8, 1):  # unaligned, dedupe nearby
        v = struct.unpack_from("<Q", data, raw + i)[0]
        if dva <= v < dend and all(abs(i - h[0] + base) > 8 for h in hits[:200]):
            hits.append((base + i, v))
    print(f"\nsection {s[0]!r}: {len(hits)} pointers into .data")
    for loc, v in hits[:60]:
        print(f"  {loc:#x} -> {v:#x} (+{v-dva:#x})")
