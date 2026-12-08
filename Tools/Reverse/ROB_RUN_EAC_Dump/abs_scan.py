import struct
from collections import Counter

path = r"C:\EAC_Dumps\Dump_20261208_210610\EAC_Launcher_decrypted.dll"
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

dsec = [s for s in secs if s[0] == ".data"][0]
dva, dend = ib + dsec[1], ib + dsec[1] + dsec[2]

t = [s for s in secs if s[0] == ".text"][0]
tva, trp, trs = t[1], t[3], t[4]
blob = data[trp:trp + trs]
base = ib + tva

hits = []
for i in range(len(blob) - 10):
    b = blob[i]
    if 0xB8 <= b <= 0xBF and (i == 0 or blob[i - 1] in (0x48, 0x4C)):
        imm = struct.unpack_from("<Q", blob, i + 1)[0]
        if dva <= imm < dend:
            hits.append((base + i, "48/4C B8+", imm, i))

print("imagebase", hex(ib), ".data", hex(dva), "-", hex(dend))
print("absolute pointers into .data:", len(hits))
cnt = Counter(h[2] for h in hits)
print("\ntop targets:")
for tgt, c in cnt.most_common(30):
    print(f"  {tgt:#x}  (+{tgt-dva:#x})  x{c}")

print("\nfirst 50 pointer refs:")
for cur, kind, imm, i in hits[:50]:
    print(f"  ins={cur:#x} -> {imm:#x} (+{imm-dva:#x})")

print("\ncontext around first 15 refs (hex, +/-32 bytes):")
for cur, kind, imm, i in hits[:15]:
    lo, hi = max(0, i - 32), min(len(blob), i + 48)
    print(f"  ins={cur:#x} tgt={imm:#x}")
    print("   ", blob[lo:hi].hex(" "))
