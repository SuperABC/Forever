# .layout 的读写和几何换算，tag_layouts.py 和渲染预览共用。写出的格式和 Tools/LayoutEditor 的保存结果一致(Tab缩进、尾逗号)。
import json
import re

KEYS = ["stairs", "elevators", "ramps", "ceilings", "grounds", "hatches", "corridors", "singles", "rows", "parkings"]
SLABS = ("ceilings", "grounds")
SIMPLE = ("hatches",)
SIDES = ("west", "east", "north", "south", "up", "down")     # 下标 = Core 的 SURFACE_SIDE


def load(path):
    s = open(path, encoding="utf-8").read()
    s = re.sub(r"/\*.*?\*/", "", s, flags=re.S)
    s = re.sub(r"(?m)^\s*//.*$", "", s)
    s = re.sub(r",(\s*[\]}])", r"\1", s)
    return json.loads(s)


def num(n):
    n = round(float(n), 6)
    return str(int(n)) if n == int(n) else repr(n)


def arr8(a):
    return "[" + ", ".join(num(v) for v in a) + "]"


def js(v):
    return json.dumps(v, ensure_ascii=False, separators=(",", ":"))


def openings(lst, name, ind):
    s = '%s"%s": [\n' % (ind, name)
    for e in lst:
        s += ind + "\t{\n" + '%s\t\t"direction": %s,\n' % (ind, e["direction"])
        if e.get("tag"):
            s += '%s\t\t"tag": %s,\n' % (ind, js(e["tag"]))
        if e.get("positions"):
            s += ind + '\t\t"positions": [\n' + "".join("%s\t\t\t%s,\n" % (ind, arr8(p)) for p in e["positions"]) + ind + "\t\t],\n"
        else:
            s += ind + '\t\t"positions": [],\n'
        s += ind + "\t},\n"
    return s + ind + "],\n"


def element(o, ind):
    s = "{\n"
    for k, v in o.items():
        if k == "rect":
            s += '%s"rect": %s,\n' % (ind, arr8(v))
        elif k == "walls":
            if v:
                s += '%s"walls": [%s],\n' % (ind, ", ".join(str(w) for w in v))
        elif k in ("doors", "windows"):
            if v:
                s += openings(v, k, ind)
        elif k == "wallTags":
            if v:
                s += '%s"wallTags": %s,\n' % (ind, js(v))
        else:
            s += '%s%s: %s,\n' % (ind, js(k), value(v, ind))
    return s + ind[1:] + "}"


def value(v, ind):
    if v is None:
        return "null"
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, (int, float)):
        return num(v)
    if isinstance(v, str):
        return js(v)
    ni = ind + "\t"
    if isinstance(v, list):
        if not v:
            return "[]"
        if all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in v):
            return arr8(v)
        return "[\n" + ",\n".join(ni + value(x, ni) for x in v) + ",\n" + ind + "]"
    if not v:
        return "{}"
    return "{\n" + ",\n".join(ni + js(k) + ": " + value(x, ni) for k, x in v.items()) + ",\n" + ind + "}"


def slab_faces(item):
    """天花板/地板条目 -> {面: 标签}(只含有标签的面)。"""
    if not isinstance(item, dict):
        return {}
    faces = {s: item["tag"] for s in SIDES} if item.get("tag") else {}
    for k, v in (item.get("tags") or {}).items():
        faces[k] = v
    return {k: v for k, v in faces.items() if v}


def slab_item(rect, faces):
    """六面相同->只写tag；六面都有但不全同->最多的那个写tag、其余写tags；有空面->只写tags。"""
    faces = {k: faces[k] for k in SIDES if faces.get(k)}
    if not faces:
        return list(rect)
    if len(faces) < 6:
        return {"rect": rect, "tags": faces}
    tags = list(faces.values())
    main = max(dict.fromkeys(tags), key=tags.count)
    rest = {k: v for k, v in faces.items() if v != main}
    return {"rect": rect, "tag": main, **({"tags": rest} if rest else {})}


def dump(d):
    out = ["{"]
    for key in list(KEYS) + [k for k in d if k not in KEYS and "Navigation" not in k]:
        arr = d.get(key)
        if not arr:
            continue
        if key in SIMPLE:
            out += ['\t"%s": [' % key] + ["\t\t%s," % arr8(i) for i in arr] + ["\t],"]
        elif key in SLABS:
            out.append('\t"%s": [' % key)
            for i in arr:
                if isinstance(i, dict) and (i.get("tag") or i.get("tags")):
                    out.append("\t\t{" + ", ".join("%s: %s" % (js(k), arr8(v) if k == "rect" else js(v)) for k, v in i.items()) + "},")
                else:
                    out.append("\t\t%s," % arr8(i["rect"] if isinstance(i, dict) else i))
            out.append("\t],")
        elif key in KEYS:
            out.append('\t"%s": [%s],' % (key, ",\n\t".join(element(o, "\t\t") for o in arr)))
        else:
            out.append("\t%s: %s," % (js(key), value(arr, "\t")))
    nav = {"nodes": [], "lines": [], "connections": []}
    out.append('\t"pedestrianNavigation": %s,' % value(d.get("pedestrianNavigation", nav), "\t"))
    out.append('\t"vehicleNavigation": %s' % value(d.get("vehicleNavigation", nav), "\t"))
    out.append("}")
    return "\n".join(out)


def solve(rect, w, h):
    """RectParams -> (x0, y0, x1, y1)，地图单位。"""
    a = (rect[0] * w + rect[1], rect[2] * h + rect[3], rect[4] * w + rect[5], rect[6] * h + rect[7])
    return min(a[0], a[2]), min(a[1], a[3]), max(a[0], a[2]), max(a[1], a[3])
