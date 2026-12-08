import struct, sys

path = r"C:\EAC_Dumps\Dump_20261208_210610\EAC_Launcher_decrypted.dll"
data = open(path, "rb").read()
print("file size:", len(data))

e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
print("e_lfanew:", hex(e_lfanew), data[e_lfanew:e_lfanew + 4])

coff = e_lfanew + 4
machine, nsec, _ts, _sym, _nsym, optsize, chars = struct.unpack_from("<HHIIIHH", data, coff)
print("machine:", hex(machine), "sections:", nsec, "opt size:", optsize, "chars:", hex(chars))

opt = coff + 20
magic = struct.unpack_from("<H", data, opt)[0]
print("magic:", hex(magic))
imagebase = struct.unpack_from("<Q", data, opt + 24)[0]
sizeofimage = struct.unpack_from("<I", data, opt + 56)[0]
sizeofheaders = struct.unpack_from("<I", data, opt + 60)[0]
print("imagebase:", hex(imagebase), "sizeofimage:", hex(sizeofimage), "sizeofheaders:", hex(sizeofheaders))

secs = opt + optsize
for i in range(nsec):
    off = secs + i * 40
    name = data[off:off + 8].rstrip(b"\0").decode("latin1")
    vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
    schars = struct.unpack_from("<I", data, off + 36)[0]
    print(f"{name:12} VS={vsize:10d} VA={vaddr:08x} RS={rawsize:10d} RP={rawptr:10d} CH={schars:08x}")

print("\nlast 64 bytes:", data[-64:].hex(" "))
