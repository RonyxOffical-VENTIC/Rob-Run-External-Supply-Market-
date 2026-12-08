import struct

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

def sec_of(target):
    rva = target - ib
    for name, va, vs, rp, rs in secs:
        if va <= rva < va + max(vs, rs):
            return name
    return "OUT"

t = [s for s in secs if s[0] == ".text"][0]
tva, trp, trs = t[1], t[3], t[4]
blob = data[trp:trp + trs]
base = ib + tva

print("accumulated section VA ranges:")
for s in secs:
    print(f"  {s[0]:12} {ib+s[1]:#x} - {ib+s[1]+s[2]:#x}")

print("\nfirst 25 '48 B8' immediates:")
n = 0
for i in range(len(blob) - 10):
    if blob[i:i+2] == b"\x48\xb8":
        imm = struct.unpack_from("<Q", blob, i+2)[0]
        print(f"  ins={base+i:#x} imm={imm:#x} sec={sec_of(imm)}")
        n += 1
        if n >= 25: break

print("\nfirst 25 RIP-relative '48 8d 05' targets:")
n = 0
for i in range(len(blob) - 8):
    if blob[i:i+3] == b"\x48\x8d\x05":
        disp = struct.unpack_from("<i", blob, i+3)[0]
        tgt = base + i + 7 + disp
        print(f"  ins={base+i:#x} tgt={tgt:#x} sec={sec_of(tgt)}")
        n += 1
        if n >= 25: break
