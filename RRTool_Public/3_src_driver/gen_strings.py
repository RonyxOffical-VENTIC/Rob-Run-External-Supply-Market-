import re

seed_path = r"C:\Users\ronyx\Desktop\RRTool\RRTool_Public\3_src_driver\na_build_seed.h"
src = open(seed_path, "r", encoding="ascii").read()

def macro(name):
    m = re.search(r'#define\s+' + name + r'\s+L"((?:[^"\\]|\\.)*)"', src)
    if not m:
        raise SystemExit("missing macro " + name)
    return m.group(1)

def unescape(s):
    return s.replace("\\\\", "\\")

names = {
    "REG": macro("NA_SEED_REG_FULLPATH"),
    "VNK": macro("NA_SEED_VN_KEY"),
    "VNI": macro("NA_SEED_VN_IODEV"),
    "DRV": macro("NA_SEED_DRV_PREFIX"),
    "DEV": macro("NA_SEED_DEV_PREFIX"),
}

# xor keystream: k = key ^ salt; k ^= k<<13; k ^= k>>5; k += 0x9E3779B9; byte = k ^ (k>>16)
key = 0x5F3A9C71

def encode(s):
    w = s.encode("utf-16le")
    k = key ^ 0x19F0FF39
    out = []
    for i, b in enumerate(w):
        k ^= (k << 13) & 0xFFFFFFFF
        k ^= k >> 17
        k ^= (k << 5) & 0xFFFFFFFF
        k = (k + 0x9E3779B9) & 0xFFFFFFFF
        out.append(b ^ ((k ^ (k >> 8) ^ (k >> 16) ^ (k >> 24)) & 0xFF))
    return out

print("/* generated from na_build_seed.h - do not edit by hand */")
print("#define NA_STR_KEY 0x%08XUL" % key)
for tag, s in names.items():
    s = unescape(s)
    enc = encode(s)
    dec = "".join(chr(c) for c in enc)
    print("static const UCHAR g_enc_%s[%d] = { %s };" % (
        tag, len(enc), ",".join("0x%02X" % b for b in enc)))
    print("/* %s chars: %d wide */" % (tag, len(s)))
