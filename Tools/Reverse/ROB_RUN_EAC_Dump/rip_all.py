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
t = [s for s in secs if s[0] == ".text"][0]
blob = data[t[3]:t[3] + t[4]]
base = ib + t[1]

hits = []
for i in range(len(blob) - 8):
    d32 = struct.unpack_from("<i", blob, i)[0]
    for dispo in range(2, 8):  # disp32 starts at instruction_offset + dispo
        ilen = dispo + 4
        ins_off = i - dispo
        if ins_off < 0: continue
        target = base + ins_off + ilen + d32
        if dva <= target < dend:
            hits.append((base + ins_off, target, i, d32, dispo, blob[ins_off]))
            break

print("displacement-driven hits into .data:", len(hits))
print("\nunique targets by frequency:")
c = Counter(h[1] for h in hits)
for tgt, n in c.most_common(40):
    print(f"  {tgt:#x} (+{tgt-dva:#x}) x{n}")

print("\nfirst 40 hits with instruction bytes:")
for ins, tgt, i, d32, dispo, op in hits[:40]:
    off = ins - base
    print(f"  ins={ins:#x} disp@{i:#x} op={op:02x} dispo={dispo} -> {tgt:#x} (+{tgt-dva:#x}) bytes={blob[max(0,off-2):off+14].hex(' ')}")
