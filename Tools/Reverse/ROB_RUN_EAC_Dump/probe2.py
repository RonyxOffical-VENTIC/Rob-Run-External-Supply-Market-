import struct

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

print("imagebase", hex(ib))
for s in secs:
    print(s[0], "VA", hex(s[1]), "VS", hex(s[2]), "RP", hex(s[3]), "RS", hex(s[4]))

t = [s for s in secs if s[0] == ".text"][0]
blob = data[t[3]:t[3] + t[4]]
print("\n.text first 128 bytes:\n", blob[:128].hex(" "))
print("\n.search for 0x00100000 little endian (data VA low):", data.find(struct.pack("<I", 0x100000)))
print("count of 48 8d 05 in .text:", blob.count(b"\x48\x8d\x05"))
print("count of 48 8d 0d in .text:", blob.count(b"\x48\x8d\x0d"))
print("count of 48 8d 15 in .text:", blob.count(b"\x48\x8d\x15"))
print("count of 8b 15 in .text:", blob.count(b"\x8b\x15"))
print("count of 8b 0d in .text:", blob.count(b"\x8b\x0d"))
print("count of 48 b8 (mov rax,imm64) in .text:", blob.count(b"\x48\xb8"))
print("count of 48 b9 in .text:", blob.count(b"\x48\xb9"))
print("count of 48 ba in .text:", blob.count(b"\x48\xba"))
print("\n.data first 256 bytes:\n", data[secs[2][3]:secs[2][3] + 256].hex(" "))
print("\n.rdata first 128 bytes:\n", data[secs[1][3]:secs[1][3] + 128].hex(" "))
