import struct

files = [
    r"C:\Users\ronyx\Downloads\77777\ROB_RUN_EAC_Dump\EAC_Launcher_decrypted.dll",
    r"C:\Users\ronyx\Downloads\77777\ROB_RUN_EAC_Dump\EAC_Launcher_memory_dump_0x7FFCCD250000.dll",
]

for path in files:
    data = open(path, "rb").read()
    print("\n===", path.split("\\")[-1], len(data), "bytes")
    found = []
    pos = 0
    while True:
        i = data.find(b"MZ", pos)
        if i < 0: break
        pos = i + 1
        if i + 0x40 > len(data): continue
        lfa = struct.unpack_from("<I", data, i + 0x3C)[0]
        if 0x40 <= lfa < 0x2000 and i + lfa + 24 <= len(data):
            if data[i + lfa:i + lfa + 4] == b"PE\0\0":
                machine, nsec = struct.unpack_from("<HH", data, i + lfa + 4)
                magic = struct.unpack_from("<H", data, i + lfa + 24)[0]
                found.append((i, lfa, machine, nsec, magic))
    print("embedded PE images:", len(found))
    for i, lfa, machine, nsec, magic in found[:30]:
        print(f"  off={i:#x} lfa={lfa:#x} machine={machine:#x} nsec={nsec} magic={magic:#x}")

    for needle in [b"EAC_Driver", b"EasyAntiCheat", b"Kraken", b"FsRtl", b"IoRegister", b"ZwQuery", b"NtQuery"]:
        c = data.count(needle)
        if c:
            first = data.find(needle)
            print(f"  string {needle!r}: {c} hits, first @{first:#x}")
