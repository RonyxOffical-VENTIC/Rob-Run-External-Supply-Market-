import sys

old = r"C:\Users\ronyx\Desktop\RRTool\RRTool_Public\3_src_driver\driver.sys"
new = r"C:\Users\ronyx\Downloads\77777\RRDriver_new\driver_new.sys"

needles = [
    "\\Device\\V73FZ_",
    "\\Driver\\T99ZC_",
    "WS_25DE",
    "WS_81E6",
    "SYSTEM\\CurrentControlSet\\Control\\WMI\\Security",
    "\\Registry\\Machine",
    "NaCF",
    "NaDrv",
]

for path in (old, new):
    data = open(path, "rb").read()
    print("\n===", path, len(data), "bytes")
    for s in needles:
        wide = s.encode("utf-16le")
        narrow = s.encode("ascii")
        print(f"  {s!r:52} wide={data.count(wide):2d} narrow={data.count(narrow):2d}")
