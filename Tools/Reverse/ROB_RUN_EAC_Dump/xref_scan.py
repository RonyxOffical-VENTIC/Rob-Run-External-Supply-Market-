import struct
from collections import Counter

path = r"C:\EAC_Dumps\Dump_20261208_210610\EAC_Launcher_decrypted.dll"
data = open(path, "rb").read()

e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
coff = e_lfanew + 4
nsec = struct.unpack_from("<H", data, coff + 2)[0]
optsize = struct.unpack_from("<H", data, coff + 16)[0]
opt = coff + 20
imagebase = struct.unpack_from("<Q", data, opt + 24)[0]

sections = []
secs = opt + optsize
for i in range(nsec):
    off = secs + i * 40
    name = data[off:off + 8].rstrip(b"\0").decode("latin1")
    vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
    sections.append((name, vaddr, vsize, rawptr, rawsize))

def va_to_off(va):
    rva = va - imagebase
    for name, vaddr, vsize, rawptr, rawsize in sections:
        if vaddr <= rva < vaddr + max(vsize, rawsize):
            return rawptr + (rva - vaddr)
    return None

text = [s for s in sections if s[0] == ".text"][0]
_, tva, tvs, trp, trs = text
blob = data[trp:trp + trs]

data_sec = [s for s in sections if s[0] == ".data"][0]
dva, dend = data_sec[1], data_sec[1] + data_sec[2]

# (opcode, disp offset, instruction length, label)
lea_patterns = [
    (b"\x48\x8d\x05", 3, 7, "lea rax"),
    (b"\x48\x8d\x0d", 3, 7, "lea rcx"),
    (b"\x48\x8d\x15", 3, 7, "lea rdx"),
    (b"\x4c\x8d\x05", 3, 7, "lea r8"),
    (b"\x4c\x8d\x0d", 3, 7, "lea r9"),
    (b"\x4c\x8d\x15", 3, 7, "lea r10"),
]
load_patterns = [
    (b"\x8b\x15", 2, 6, "mov edx,[rip]"),
    (b"\x8b\x0d", 2, 6, "mov ecx,[rip]"),
    (b"\x8b\x05", 2, 6, "mov eax,[rip]"),
    (b"\x44\x8b\x35", 3, 7, "mov r14d,[rip]"),
    (b"\x44\x8b\x3d", 3, 7, "mov r15d,[rip]"),
    (b"\x44\x8b\x05", 3, 7, "mov r8d,[rip]"),
    (b"\x44\x8b\x0d", 3, 7, "mov r9d,[rip]"),
]

def resolve(va, dispo, instrlen):
    off = va_to_off(va)
    if off is None or off + dispo + 4 > len(data):
        return None
    disp = struct.unpack_from("<i", data, off + dispo)[0]
    return va + instrlen + disp

hits = []
for i in range(len(blob) - 8):
    cur_va = imagebase + tva + i
    for op, dispo, ilen, label in lea_patterns + load_patterns:
        if blob[i:i + len(op)] == op:
            tgt = resolve(cur_va, dispo, ilen)
            if tgt is not None and dva <= tgt < dend:
                hits.append((cur_va, label, tgt, i))

print("imagebase", hex(imagebase), ".data va", hex(dva), "-", hex(dend))
print("hits:", len(hits))
print("\nLEA targets into .data (unique, with count):")
cnt = Counter(h[2] for h in hits if h[1].startswith("lea"))
for tgt, c in sorted(cnt.items()):
    print(f"  {tgt:#x}  (+{tgt-dva:#x})  x{c}")

print("\nFirst 40 hits with context:")
for cur, label, tgt, i in hits[:40]:
    print(f"  ins={cur:#x} {label:16} -> {tgt:#x} (+{tgt-dva:#x})")

print("\nDWORD loads from .data (first 40):")
loads = [h for h in hits if not h[1].startswith("lea")]
for cur, label, tgt, i in loads[:40]:
    off = va_to_off(tgt)
    val = struct.unpack_from("<I", data, off)[0] if off is not None else 0
    print(f"  ins={cur:#x} {label:16} -> {tgt:#x} (+{tgt-dva:#x}) value={val} ({val:#x})")
