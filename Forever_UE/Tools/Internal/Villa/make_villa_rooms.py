# 别墅(building_residence_low)的户型表：从 Resource/Layouts/preset_villa_<key>_f<n>.layout 里读出每个 single 槽位的
# 矩形和门窗洞，配上下面 KINDS 里写的房间用途，生成 Source/Basic/map/building_residence_low_rooms.h。
# 别墅建筑 mod 按这张表在每个房间里摆家具(building_residence_low_furnish.h)，所以：
#   - 手改了别墅模板(挪墙、挪门窗、加减 single)之后要重新跑一遍这个脚本，再重编 Basic；
#   - 加减了 single、或者想换某个房间的用途，改下面的 KINDS(顺序=模板里 singles 的顺序)。
# 用法(在 Forever_UE 目录下)：python Tools/Internal/Villa/make_villa_rooms.py
import io
import json
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
LAYOUTS = os.path.join(ROOT, "Resource", "Layouts")
HEADER = os.path.join(ROOT, "Source", "Basic", "map", "building_residence_low_rooms.h")

# 房间用途 -> C++ 枚举名。车库不摆家具(整间是一个车位)。
KIND_ENUM = [
    ("garage", "车库"), ("living", "客厅"), ("dining", "餐厅"), ("kitchen", "厨房"), ("kitchen_dining", "餐厨"),
    ("study", "书房"), ("master", "主卧"), ("bedroom", "卧室"), ("bath", "卫生间"), ("master_bath", "主卫"),
    ("storage", "储藏"), ("family", "家庭室/起居室/小厅"), ("tea", "茶室"), ("laundry", "洗衣间"), ("closet", "衣帽间"),
    ("studio", "画室"), ("view", "观景房/塔楼间"), ("mudroom", "玄关间"),
]

# 每套别墅每层每个 single 槽位的用途，顺序=模板里 singles 的顺序(设计时的房间名见 building_residence_low.md"八套别墅")。
KINDS = {
    "a": [["living", "dining", "kitchen", "study"],
          ["master", "bedroom", "bath", "bedroom", "bedroom"],
          ["storage", "family"]],
    "b": [["living", "tea", "study", "bedroom", "kitchen", "dining"],
          ["master", "master_bath", "bedroom", "family", "bedroom", "bedroom"],
          ["studio", "storage"]],
    "c": [["living", "kitchen_dining"],
          ["master", "bedroom", "family", "bath", "closet"],
          ["study", "storage", "tea"]],
    "d": [["living", "dining", "kitchen", "tea"],
          ["bedroom", "bedroom", "master", "bath"],
          ["study", "bedroom"],
          ["view"]],
    "e": [["garage", "laundry", "storage", "kitchen", "bath", "living"],
          ["bedroom", "bedroom", "study", "bath", "master"],
          ["storage", "family"]],
    "f": [["garage", "living", "kitchen_dining"],
          ["master", "family", "bedroom", "bedroom", "bath"],
          ["tea", "study"]],
    "g": [["garage", "mudroom", "living", "kitchen", "dining"],
          ["bedroom", "master", "bedroom", "bedroom"],
          ["study", "family"],
          ["view"]],
    "h": [["garage", "living", "storage", "kitchen_dining"],
          ["bedroom", "bedroom", "master_bath", "master", "study"],
          ["storage", "family"]],
}


def load(path):
    text = io.open(path, encoding="utf-8").read()
    text = re.sub(r",(\s*[}\]])", r"\1", text)  # 模板里有尾逗号
    return json.loads(text)


def fmt(value):
    text = ("%.6f" % value).rstrip("0").rstrip(".")
    if text in ("-0", ""):
        text = "0"
    return text + ("f" if "." in text else ".f")


def main():
    kind_index = {name: i for i, (name, _) in enumerate(KIND_ENUM)}
    rooms, doors, windows = [], [], []
    problems = []
    for key in sorted(KINDS):
        for level, kinds in enumerate(KINDS[key]):
            name = "preset_villa_%s_f%d" % (key, level + 1)
            path = os.path.join(LAYOUTS, name + ".layout")
            singles = load(path).get("singles", [])
            if len(singles) != len(kinds):
                problems.append("%s: 模板里有 %d 个 single，KINDS 里写了 %d 个" % (name, len(singles), len(kinds)))
                continue
            for slot, (single, kind) in enumerate(zip(singles, kinds)):
                if kind not in kind_index:
                    problems.append("%s single %d: 不认识的用途 %s" % (name, slot, kind))
                    continue
                door_begin, window_begin = len(doors), len(windows)
                for field, out in (("doors", doors), ("windows", windows)):
                    for group in single.get(field, []):
                        for pos in group.get("positions", []):
                            # positions: [沿墙起点比例, 偏移, 高度起点比例, 偏移, 沿墙终点比例, 偏移, 高度终点比例, 偏移]
                            out.append((group["direction"], pos[0], pos[1], pos[4], pos[5]))
                rooms.append((key, level, slot, kind, single["rect"], door_begin, len(doors) - door_begin,
                              window_begin, len(windows) - window_begin))
    if problems:
        for line in problems:
            print("ERROR", line)
        return 1

    out = []
    out.append("#pragma once")
    out.append("")
    out.append("// 由 Tools/Internal/Villa/make_villa_rooms.py 生成，不要手改(手改了别墅模板就重新跑一遍脚本)。")
    out.append("// 别墅八套模板里每个single槽位的用途、矩形和门窗洞，building_residence_low_furnish.h 据此在房间里摆家具。")
    out.append("")
    out.append("enum VillaRoomKind : unsigned char {")
    for name, comment in KIND_ENUM:
        out.append("\tVILLA_ROOM_%s, // %s" % (name.upper(), comment))
    out.append("};")
    out.append("")
    out.append("// 房间墙上的一个门/窗洞：wall是FACE_*(0西1东2北3南，模板原样=face 2)，沿墙从西到东/从北到南，")
    out.append("// 位置=比例*这面墙的长度+偏移(地图单位)，和.layout里positions的写法一样。")
    out.append("struct VillaOpeningDef {")
    out.append("\tunsigned char wall;")
    out.append("\tfloat beginRatio, beginOffset, endRatio, endOffset;")
    out.append("};")
    out.append("")
    out.append("// 一个single槽位：rect是.layout里的8个数(楼体范围内的比例+偏移，x1/y1/x2/y2)。")
    out.append("struct VillaRoomDef {")
    out.append("\tchar villa;       // 'a'~'h'")
    out.append("\tsigned char level; // 0=1楼")
    out.append("\tsigned char slot;  // 这一层第几个single")
    out.append("\tVillaRoomKind kind;")
    out.append("\tfloat rect[8];")
    out.append("\tshort doorBegin, doorCount;     // kVillaDoors里的一段")
    out.append("\tshort windowBegin, windowCount; // kVillaWindows里的一段")
    out.append("};")
    out.append("")
    for label, items in (("kVillaDoors", doors), ("kVillaWindows", windows)):
        out.append("static const VillaOpeningDef %s[] = {" % label)
        for wall, a0r, a0o, a1r, a1o in items:
            out.append("\t{ %d, %s, %s, %s, %s }," % (wall, fmt(a0r), fmt(a0o), fmt(a1r), fmt(a1o)))
        out.append("};")
        out.append("")
    out.append("static const VillaRoomDef kVillaRooms[] = {")
    for key, level, slot, kind, rect, db, dc, wb, wc in rooms:
        out.append("\t{ '%s', %d, %d, VILLA_ROOM_%s, { %s }, %d, %d, %d, %d }," % (
            key, level, slot, kind.upper(), ", ".join(fmt(v) for v in rect), db, dc, wb, wc))
    out.append("};")
    out.append("")
    io.open(HEADER, "w", encoding="utf-8", newline="").write("\r\n".join(out))
    print("wrote %s: %d rooms, %d doors, %d windows" % (os.path.relpath(HEADER, ROOT), len(rooms), len(doors), len(windows)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
