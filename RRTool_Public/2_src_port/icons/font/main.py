import json
import math
import subprocess

# coding=utf8
# the above tag defines encoding for this document and is for Python 2.x compatibility

import re


def parse_icomoon_json() -> dict[str, dict]:
    icomoon_data: dict = {}

    with open('selection.json', 'r', encoding='utf-8') as f:
        icomoon_json = json.load(f)["icons"]

    icons: dict[str, dict] = {}

    for icon in icomoon_json:
        icons[icon["properties"]["name"]] = {
            'hex_code': '0x' + str(hex(icon["properties"]["code"]))[2::].upper(),
            'code': '\\u' + str(hex(icon["properties"]["code"])[2::]),
            'count': len(icon["properties"]["codes"]) if icon["properties"].get("codes") is not None else 1,
            'multicolor': icon.get("attrs") is not None
        }

        if icons[icon["properties"]["name"]]["multicolor"]:
            colors: list[list[str]] = []

            for attr in icon["icon"]["attrs"]:
                if attr.get("fill") is None or attr["fill"] == "none":
                    color: list[str] = ["0.F", "0.F", "0.F", "1.F"]
                else:
                    regex = r"rgb\(([0-9]+), ([0-9]+), ([0-9]+)\)"

                    matches = re.finditer(regex, attr["fill"], re.MULTILINE)

                    match = matches.__next__()

                    color: list[str] = [str(round(float(match.group(1)) / 255, 3)) + "F",
                                        str(round(float(match.group(2)) / 255, 3)) + "F",
                                        str(round(float(match.group(3)) / 255, 3)) + "F"]
                    if attr.get("opacity") is not None:
                        color.append(str(attr["opacity"]) + "F")
                    else:
                        color.append("1.F")

                print("color: " + str(color))

                colors.append(color)

            icons[icon["properties"]["name"]]["colors"] = colors
    return icons


def write_icomoon_icons_header(icons: dict[str, dict]) -> None:
    header_define = "ICOMOON_ICONS_H"

    header_begin = "#ifndef " + header_define + "\n#define " + header_define + "\n"
    header_end = "\n#endif // " + header_define + "\n"

    header_icons: list[str] = []

    icon_colors_begin = ("#include <unordered_map>\n"
                         "#include <vector>\n"
                         "#include <cstdint>\n"
                         "\n"
                         "static std::unordered_map<uint32_t, std::vector<uint32_t>> g_icon_colors {")
    icon_colors_end = "};"

    icon_colors: list[str] = []

    for icon in icons:
        header_icons.append("#define ICON_" + icon.upper().replace('-', '_') + ' "' + icons[icon]["code"] + '"')
        if (icons[icon]["multicolor"]):
            colors: list[str] = []

            for color in icons[icon]["colors"]:
                colors.append("ImGui::ColorConvertFloat4ToU32({" + (', '.join(color)).upper() + "})")
            icon_colors.append("\t{" + icons[icon]['hex_code'] + ", {" + ", ".join(colors) + "}}")

    with open("icomoon_icons.h", 'w', encoding='utf-8') as f:
        f.write(header_begin
                + '\n'
                + '\n'.join(header_icons)
                + '\n\n'
                + (icon_colors_begin + '\n' + ', \n'.join(icon_colors) + '\n' + icon_colors_end)
                + header_end
                )


def write_icomoon_font_header(path: str) -> None:
    header_define = "ICOMOON_FONT_H"

    header_begin = "#ifndef " + header_define + "\n#define " + header_define + "\n\n"
    header_end = "\n#endif // " + header_define

    translate_output = (subprocess.check_output(['FONT-MEM.exe', '-base85', path, "icomoon"]).decode())
    translate_output = translate_output.replace("\r", "").strip("\n") + '\n'

    with open("icomoon_font.h", 'w', encoding='utf-8') as f:
        f.write(header_begin + translate_output + header_end)


icomoon_icons: dict[str, dict] = parse_icomoon_json()
write_icomoon_icons_header(icomoon_icons)
write_icomoon_font_header("fonts/icomoon.ttf")
