import struct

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
blob = data[d[3]:d[3] + d[4]]
N = len(blob)
print(".data blob length:", N)

# A[i] = c[i] - c[i+1] + 3 (mod 256);  d[i] = A[i] + d[i+2]
# S[k] = sum of A[12],A[14]..A[k] (even), T[k] = sum of A[13],A[15]..A[k] (odd)
S = [0] * N
T = [0] * N
run = 0
for i in range(12, N - 1, 2):
    run = (run + blob[i] - blob[i + 1] + 3) & 0xFF
    S[i] = run
run = 0
for i in range(13, N - 1, 2):
    run = (run + blob[i] - blob[i + 1] + 3) & 0xFF
    T[i] = run

hits = []
for n in range(20, N + 1):
    if n % 2 == 0:
        d12 = S[n - 2]
        d13 = (T[n - 3] + ((blob[n - 1] + 3 - 3 * n) & 0xFF)) & 0xFF
    else:
        d12 = (S[n - 3] + ((blob[n - 1] + 3 - 3 * n) & 0xFF)) & 0xFF
        d13 = T[n - 2]
    if d12 == 0x4D and d13 == 0x5A:  # MZ
        size = struct.unpack_from("<I", blob, 0)[0] if n % 2 == 0 else 0
        hits.append((n, d12, d13))

print("lengths producing MZ at decrypted offset 12:", len(hits))
for n, a, b in hits[:60]:
    print(f"  n={n} ({n:#x})")

# Also test raw-data MZ at 12 directly (unencrypted blob)
raw = []
for i in range(0, N - 16):
    if blob[i + 12:i + 14] == b"MZ":
        sz = struct.unpack_from("<I", blob, i)[0]
        if 0x1000 <= sz <= 0x2000000:
            raw.append((i, sz))
print("\nraw MZ@12 candidates:", len(raw))
for i, sz in raw[:20]:
    print(f"  off={i:#x} size={sz} ({sz:#x})")
