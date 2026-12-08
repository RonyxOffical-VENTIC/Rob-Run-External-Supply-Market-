import struct, math

path = r"C:\Users\ronyx\Downloads\77777\ROB_RUN_EAC_Dump\EAC_Launcher_decrypted.dll"
data = open(path, "rb").read()
e = struct.unpack_from("<I", data, 0x3C)[0]
nsec = struct.unpack_from("<H", data, e + 6)[0]
optsize = struct.unpack_from("<H", data, e + 20)[0]
opt = e + 24
secs = []
for i in range(nsec):
    o = opt + optsize + i * 40
    name = data[o:o + 8].rstrip(b"\0").decode("latin1")
    vs, va, rs, rp = struct.unpack_from("<IIII", data, o + 8)
    secs.append((name, va, vs, rp, rs))

d = [s for s in secs if s[0] == ".data"][0]
start, size = d[3], d[4]
blob = data[start:start + size]
print(f".data raw {start:#x} size {size:#x} ({len(blob)} bytes)")

# entropy map per 1MB
print("\nper-1MB entropy / zero ratio:")
for i in range(0, len(blob), 1024 * 1024):
    chunk = blob[i:i + 1024 * 1024]
    counts = [0] * 256
    for b in chunk:
        counts[b] += 1
    ent = -sum((c / len(chunk)) * math.log2(c / len(chunk)) for c in counts if c)
    zr = counts[0] / len(chunk)
    print(f"  +{i:08x}  H={ent:.3f}  zero={zr:.4f}  head={chunk[:12].hex(' ')}")

# Kraken header signature: uint32 size at 0, MZ at 12
print("\nKraken-style header candidates (size@0 plausible, MZ@12):")
found = 0
for i in range(0, len(blob) - 16):
    sz = struct.unpack_from("<I", blob, i)[0]
    if 0x10000 <= sz <= 0x2000000 and blob[i + 12:i + 14] == b"MZ":
        print(f"  fileoff={start+i:#x} (.data+{i:#x}) size={sz} ({sz:#x})")
        found += 1
        if found >= 40: break
print("total shown:", found)

# raw deflate streams producing MZ
print("\nraw-deflate candidates producing MZ:")
import zlib
found = 0
for i in range(0, len(blob) - 32, 1):
    if blob[i] & 0x0F != 8:
        continue
    try:
        dco = zlib.decompressobj(-15)
        out = dco.decompress(blob[i:i + 65536], 64)
        if out[:2] == b"MZ":
            print(f"  fileoff={start+i:#x} (.data+{i:#x}) first={out[:32].hex(' ')}")
            found += 1
            if found >= 20: break
    except Exception:
        pass
print("total shown:", found)
