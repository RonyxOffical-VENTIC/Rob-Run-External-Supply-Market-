import os, struct
from collections import Counter

def encrypt(p):
    p = bytearray(p); n = len(p)
    if n >= 2:
        p[0] = (p[0] + p[1]) & 0xFF
        for i in range(1, n - 1): p[i] = (p[i] - (-3 * i - p[i + 1])) & 0xFF
        p[n - 1] = (p[n - 1] - (3 - 3 * n)) & 0xFF
    return bytes(p)

def decrypt(c):
    p = bytearray(c); n = len(p)
    if n >= 2:
        p[n - 1] = (p[n - 1] + 3 - 3 * n) & 0xFF
        for i in range(n - 2, 0, -1): p[i] = (p[i] + (-3 * i - p[i + 1])) & 0xFF
        p[0] = (p[0] - p[1]) & 0xFF
    return bytes(p)

def fast(c, n):
    A = lambda i: (c[i] - c[i + 1] + 3) & 0xFF
    tail = (c[n - 1] + 3 - 3 * n) & 0xFF
    if n % 2 == 0:
        d12 = 0
        for i in range(12, n - 1, 2): d12 = (d12 + A(i)) & 0xFF
        d13 = 0
        for i in range(13, n - 2, 2): d13 = (d13 + A(i)) & 0xFF
        d13 = (d13 + tail) & 0xFF
    else:
        d12 = 0
        for i in range(12, n - 2, 2): d12 = (d12 + A(i)) & 0xFF
        d12 = (d12 + tail) & 0xFF
        d13 = 0
        for i in range(13, n - 1, 2): d13 = (d13 + A(i)) & 0xFF
    return d12, d13

for t in range(500):
    n = 25 + (t * 17) % 900
    plain = bytearray(os.urandom(n)); plain[12], plain[13] = 0x4D, 0x5A
    c = encrypt(plain); full = decrypt(c)
    if (full[12], full[13]) != fast(c, n):
        print("FORMULA FAIL", n, (full[12], full[13]), fast(c, n)); break
else:
    print("O(1) formula vs full decrypt: OK (500 trials)")

path = r"C:\Users\ronyx\Downloads\77777\ROB_RUN_EAC_Dump\EAC_Launcher_decrypted.dll"
data = open(path, "rb").read()
e = struct.unpack_from("<I", data, 0x3C)[0]
nsec = struct.unpack_from("<H", data, e + 6)[0]
optsize = struct.unpack_from("<H", data, e + 20)[0]
opt = e + 24
for i in range(nsec):
    o = opt + optsize + i * 40
    if data[o:o + 5] == b".data":
        vs, va, rs, rp = struct.unpack_from("<IIII", data, o + 8)
        blob = data[rp:rp + rs]; break

N = len(blob)
S = [0] * N; T = [0] * N
r = 0
for i in range(12, N - 1, 2):
    r = (r + blob[i] - blob[i + 1] + 3) & 0xFF; S[i] = r
r = 0
for i in range(13, N - 1, 2):
    r = (r + blob[i] - blob[i + 1] + 3) & 0xFF; T[i] = r

hits = []
for n in range(20, N + 1):
    tail = (blob[n - 1] + 3 - 3 * n) & 0xFF
    if n % 2 == 0:
        a, b = S[n - 2], (T[n - 3] + tail) & 0xFF
    else:
        a, b = (S[n - 3] + tail) & 0xFF, T[n - 2]
    if a == 0x4D and b == 0x5A: hits.append(n)

print("hits:", len(hits), "of", N)
print("S distinct values:", len(set(S[12:])), "T distinct:", len(set(T[13:])))
print("S most common:", Counter(S[12:]).most_common(5))

print("\nverify first 12 hits by full decryption:")
for n in hits[:12]:
    d = decrypt(blob[:n])
    print(f"  n={n:9d} head={d[:20].hex(' ')} sizefield={struct.unpack_from('<I', d, 0)[0]}")
