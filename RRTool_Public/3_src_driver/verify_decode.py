import re

src = open(r"C:\Users\ronyx\Downloads\77777\RRDriver_new\sc_drv_new.c").read()
seed = open(r"C:\Users\ronyx\Desktop\RRTool\RRTool_Public\3_src_driver\na_build_seed.h").read()

def mac(n):
    m = re.search(r'#define\s+' + n + r'\s+L"((?:[^"\\]|\\.)*)"', seed)
    return m.group(1).replace("\\\\", "\\")

exp = {
    "REG": mac("NA_SEED_REG_FULLPATH"),
    "VNK": mac("NA_SEED_VN_KEY"),
    "VNI": mac("NA_SEED_VN_IODEV"),
    "DRV": mac("NA_SEED_DRV_PREFIX"),
    "DEV": mac("NA_SEED_DEV_PREFIX"),
}

k0 = 0x5F3A9C71 ^ 0x19F0FF39
all_ok = True
for tag, want in exp.items():
    m = re.search(r"g_enc_" + tag + r"\[\d+\] = \{([^}]*)\}", src)
    enc = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1))]
    k = k0
    out = bytearray()
    for b in enc:
        k ^= (k << 13) & 0xFFFFFFFF
        k ^= k >> 17
        k ^= (k << 5) & 0xFFFFFFFF
        k = (k + 0x9E3779B9) & 0xFFFFFFFF
        out.append(b ^ ((k ^ (k >> 8) ^ (k >> 16) ^ (k >> 24)) & 0xFF))
    got = out.decode("utf-16le")
    ok = got == want
    all_ok &= ok
    print(f"{tag}: {'OK' if ok else 'FAIL'}  {got!r}")

print("ALL_OK" if all_ok else "MISMATCH")
