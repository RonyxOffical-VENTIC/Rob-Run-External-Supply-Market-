import os, struct

def encrypt(p):
    n = len(p)
    p = bytearray(p)
    if n >= 2:
        p[0] = (p[0] + p[1]) & 0xFF
        for i in range(1, n - 1):
            p[i] = (p[i] - (-3 * i - p[i + 1])) & 0xFF
        p[n - 1] = (p[n - 1] - (3 - 3 * n)) & 0xFF
    return bytes(p)

def decrypt(c):
    n = len(c)
    p = bytearray(c)
    if n >= 2:
        p[n - 1] = (p[n - 1] + 3 - 3 * n) & 0xFF
        for i in range(n - 2, 0, -1):
            p[i] = (p[i] + (-3 * i - p[i + 1])) & 0xFF
        p[0] = (p[0] - p[1]) & 0xFF
    return bytes(p)

# sanity: encrypt then decrypt must round-trip
for trial in range(200):
    n = 20 + (trial * 7) % 500
    plain = os.urandom(n)
    assert decrypt(encrypt(plain)) == plain, f"roundtrip failed n={n}"
print("roundtrip: OK")

# test O(1) d[12] formula against full decrypt
def fast_d12_d13(c, n):
    A = lambda i: (c[i] - c[i + 1] + 3) & 0xFF
    if n % 2 == 0:
        d12 = 0
        for i in range(12, n - 1, 2): d12 = (d12 + A(i)) & 0xFF
        d13 = 0
        for i in range(13, n - 2, 2): d13 = (d13 + A(i)) & 0xFF
        d13 = (d13 + ((c[n - 1] + 3 - 3 * n) & 0xFF)) & 0xFF
    else:
        d12 = 0
        for i in range(12, n - 3, 2): d12 = (d12 + A(i)) & 0xFF
        d12 = (d12 + ((c[n - 1] + 3 - 3 * n) & 0xFF)) & 0xFF
        d13 = 0
        for i in range(13, n - 1, 2): d13 = (d13 + A(i)) & 0xFF
    return d12, d13

for trial in range(200):
    n = 20 + (trial * 13) % 800
    plain = bytearray(os.urandom(n))
    plain[12], plain[13] = 0x4D, 0x5A  # force MZ
    c = encrypt(plain)
    full = decrypt(c)
    f12, f13 = fast_d12_d13(c, n)
    if (full[12], full[13]) != (f12, f13):
        print("MISMATCH", n, (full[12], full[13]), (f12, f13))
        break
else:
    print("O(1) d12/d13 formula: OK")

# now measure hit rate on real .data with the validated formula
path = r"C:\Users\ronyx\Downloads\77777\ROB_RUN_EAC_Dump\EAC_Launcher_decrypted.dll"
data = open(path, "rb").read()
e = struct.unpack_from("<I", data, 0x3C)[0]
nsec = struct.unpack_from("<H", data, e + 6)[0]
optsize = struct.unpack_from("<H", data, e + 20)[0]
opt = e + 24
for i in range(nsec):
    o = opt + optsize + i * 40
    name = data[o:o + 8].rstrip(b"\0").decode("latin1")
    if name == ".data":
        vs, va, rs, rp = struct.unpack_from("<IIII", data, o + 8)
        blob = data[rp:rp + rs]
        break

N = len(blob)
S = [0] * N; T = [0] * N
run = 0
for i in range(12, N - 1, 2):
    run = (run + blob[i] - blob[i + 1] + 3) & 0xFF; S[i] = run
run = 0
for i in range(13, N - 1, 2):
    run = (run + blob[i] - blob[i + 1] + 3) & 0xFF; T[i] = run

hits = []
for n in range(20, N + 1):
    tail = (blob[n - 1] + 3 - 3 * n) & 0xFF
    if n % 2 == 0:
        d12 = S[n - 2]
        d13 = (T[n - 3] + tail) & 0xFF
    else:
        d12 = (S[n - 3] + tail) & 0xFF
        d13 = T[n - 2]
    if d12 == 0x4D and d13 == 0x5A:
        hits.append(n)
print("real .data MZ@12 length hits:", len(hits), "rate:", len(hits) / N)
print("first 20:", hits[:20])
