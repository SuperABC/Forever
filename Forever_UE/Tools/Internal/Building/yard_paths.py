# 从一楼模板生成“哪里盖了东西、哪里要走人走车”的表：Source/Basic/map/building_yard_paths.h，室外布置库(building_yard)用它找空地。
# 用法： python yard_paths.py      改了任何一楼模板的墙体位置或导航，都要重新运行。
# 占用矩形 = 所有元素的矩形 + 楼体范围内没有铺地板的洞 + 露天车位；通路 = 行人/车行导航里露天的每一段，外加出入口直通地块外的延长线。
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout_io import load, solve  # noqa: E402
from structures import FAMILIES    # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
LAYOUTS = os.path.join(HERE, "..", "..", "..", "Resource", "Layouts")
OUT = os.path.join(HERE, "..", "..", "..", "Source", "Basic", "map", "building_yard_paths.h")
ELEMENTS = ("corridors", "singles", "rows", "stairs", "elevators", "ramps")
KEYS = {"single": "singles", "row": "rows", "corridor": "corridors", "stair": "stairs", "elevator": "elevators", "ramp": "ramps", "parking": "parkings"}
FAR = 5.0                       # 出入口往外延长的距离(地图单位)
HALF = {"pedestrianNavigation": 0.11, "vehicleNavigation": 0.24}      # 通路的半宽(地图单位)


def number(v):
    text = "%.5g" % v
    return text + ("f" if "." in text or "e" in text else ".f")


def line_point(line, vertex):
    """折线的第vertex个顶点：begin、中间点、end。"""
    points = [line["begin"], *line.get("points", line.get("vertices", [])), line["end"]]
    return points[vertex]


def paths(data, key):
    nav = data.get(key) or {}
    nodes, lines, result = nav.get("nodes", []), nav.get("lines", []), []

    def point(end):
        kind = end["type"]
        if kind == "node":
            return nodes[end["idx"]]["position"]
        if kind == "line" and end.get("vertex", -1) >= 0:
            return line_point(lines[end["idx"]], end["vertex"])
        if kind in KEYS and end["idx"] < len(data.get(KEYS[kind], [])):
            e = data[KEYS[kind]][end["idx"]]
            r = e["rect"] if isinstance(e, dict) else e
            return [(r[0] + r[4]) / 2, (r[1] + r[5]) / 2, (r[2] + r[6]) / 2, (r[3] + r[7]) / 2]
        return None

    for line in lines:
        points = [line["begin"], *line.get("points", line.get("vertices", [])), line["end"]]
        result += [(a, b) for a, b in zip(points, points[1:])]
    for c in nav.get("connections", []):
        a, b = point(c["begin"]), point(c["end"])
        kinds = (c["begin"]["type"], c["end"]["type"])
        if a and b:
            result.append((a, b))
        elif a and kinds[1] in ("outside", "entrance", "exit") or b and kinds[0] in ("outside", "entrance", "exit"):
            p = a or b
            result.append((p, [p[0], p[1], 0, -FAR]))                                  # 正门那边的路
            if key == "vehicleNavigation" and (p[0] > 0.9 and abs(p[1]) < 1e-6 and p[0] == 1):
                result.append((p, [1, FAR, p[2], p[3]]))                               # 从侧面出去的车道
            if key == "vehicleNavigation" and p[2] == 1 and p[3] >= -1e-6:
                result.append((p, [p[0], p[1], 1, FAR]))
    return result


def holes_of(rects, grounds, size):
    """楼体里既没有元素、也没铺地板的地方(坡道口、水面、停机坪)，拆成矩形。"""
    edges = []
    for axis, i in ((0, 0), (1, 2)):
        pos = {}
        for r in rects + grounds + [[0, 0, 0, 0, 1, 0, 1, 0]]:
            for e in ((r[i], r[i + 1]), (r[i + 4], r[i + 5])):
                v = round(e[0] * size[axis] + e[1], 4)
                if -1e-6 <= v <= size[axis] + 1e-6:
                    pos.setdefault(v, e)
        edges.append(sorted(pos.items()))
    xs, ys = edges
    covered = [solve(r, *size) for r in rects + grounds]
    empty = {(i, j) for i in range(len(xs) - 1) for j in range(len(ys) - 1)
             if not any(r[0] <= (xs[i][0] + xs[i + 1][0]) / 2 <= r[2] and r[1] <= (ys[j][0] + ys[j + 1][0]) / 2 <= r[3] for r in covered)}
    result = []
    while empty:
        i, j = min(empty)
        j2 = j
        while (i, j2 + 1) in empty:
            j2 += 1
        i2 = i
        while all((i2 + 1, k) in empty for k in range(j, j2 + 1)):
            i2 += 1
        empty -= {(a, b) for a in range(i, i2 + 1) for b in range(j, j2 + 1)}
        result.append([*xs[i][1], *ys[j][1], *xs[i2 + 1][1], *ys[j2 + 1][1]])
    return result


def inside(r, items):
    """矩形r的中心和四角都在某个元素里(室内车位)。"""
    points = [((r[0] + r[2]) / 2, (r[1] + r[3]) / 2)] + [(x, y) for x in (r[0] + 1e-3, r[2] - 1e-3) for y in (r[1] + 1e-3, r[3] - 1e-3)]
    return all(any(q[0] <= x <= q[2] and q[1] <= y <= q[3] for q in items) for x, y in points)


def main():
    rows, tables = [], []
    for family in FAMILIES:
        for f in sorted(os.listdir(LAYOUTS)):
            name = f[:-7]
            if not f.startswith(family["prefix"]):
                continue
            suffix = name[len(family["prefix"]):]
            if not (suffix.startswith("fg") or suffix.endswith("_f1") or family.get("ground")):
                continue
            data = load(os.path.join(LAYOUTS, f))
            size = family["sizes"][0]
            rects = [e["rect"] for k in ELEMENTS for e in data.get(k, [])]
            solid = [solve(r, *size) for r in rects]
            grounds = [g["rect"] if isinstance(g, dict) else g for g in data.get("grounds", [])]
            floor = [solve(g, *size) for g in grounds]
            rects += holes_of(rects, grounds, size)
            for parking in data.get("parkings", []):                       # 露天车位也不能摆东西
                r = parking["rect"] if isinstance(parking, dict) else parking
                if not inside(solve(r, *size), solid):
                    rects.append(r)
            hit = lambda items, x, y: any(r[0] <= x <= r[2] and r[1] <= y <= r[3] for r in items)
            holes = sum(1 for i in range(80) for j in range(80) if not hit(solid, size[0] * (i + .5) / 80, size[1] * (j + .5) / 80)
                        and not hit(floor, size[0] * (i + .5) / 80, size[1] * (j + .5) / 80))
            free = sum(1 for i in range(80) for j in range(80) if not hit(solid, size[0] * (i + .5) / 80, size[1] * (j + .5) / 80))
            segments = []
            for key, half in HALF.items():
                for a, b in paths(data, key):
                    pa, pb = (a[0] * size[0] + a[1], a[2] * size[1] + a[3]), (b[0] * size[0] + b[1], b[2] * size[1] + b[3])
                    if all(hit(solid, pa[0] + (pb[0] - pa[0]) * t / 20, pa[1] + (pb[1] - pa[1]) * t / 20) for t in range(21)):
                        continue                        # 全程在屋里
                    segments.append([*a, *b, half])
            print("%-38s 元素%3d 露天通路%3d 楼体内空地%4.1f%% 没铺地%4.1f%%" % (name, len(rects), len(segments), free / 64, holes / 64))
            ident = "k_" + "".join(c if c.isalnum() else {"+": "p", "-": "m"}.get(c, "_") for c in name[len("preset_"):])
            tables.append("\tconst YardRect %s_solid[] = {\n%s\t};\n" % (ident, "".join("\t\t{ %s },\n" % ", ".join(number(v) for v in r) for r in rects)))
            if segments:
                tables.append("\tconst YardPath %s_paths[] = {\n%s\t};\n" % (ident, "".join("\t\t{ %s },\n" % ", ".join(number(v) for v in s) for s in segments)))
            rows.append('\t\t{ "%s", %s_solid, %d, %s, %d },\n' % (name, ident, len(rects), ident + "_paths" if segments else "nullptr", len(segments)))
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write('''#pragma once

// 由 Tools/Internal/Building/yard_paths.py 从一楼模板生成，不要手改(改了模板就重新运行)。
// 坐标是模板系(朝北)、楼体局部的(比例, 偏移)，偏移是地图单位，和.layout一样。

namespace {
	struct YardRect { float x0, ox0, y0, oy0, x1, ox1, y1, oy1; };          // 盖了东西的矩形
	struct YardPath { float x0, ox0, y0, oy0, x1, ox1, y1, oy1, half; };     // 露天通路的一段，half=半宽
	struct YardTemplate { const char* name; const YardRect* solid; int solidCount; const YardPath* paths; int pathCount; };

''' + "".join(tables) + "\n\tconst YardTemplate kYardTemplates[] = {\n" + "".join(rows) + "\t};\n}\n")
    print(len(rows), "个一楼模板", os.path.getsize(OUT) // 1024, "KB")


if __name__ == "__main__":
    main()
