# 生成道路单元网格(纯 numpy 写 glb，不用 Blender)：/Game/Asset/Core/Roadnet/Unit/Mesh/default_<6位>[_t|_b]。
#   6 位 = side0 的 车行/停车/人行 车道数，再 side1 的。车行 0~3，停车和人行 0/1，每条宽 5 米。
#   去掉不合理的组合：两侧都没有车行道；某侧有停车道却没有车行道。剩 192 种，每种三版：普通、_t 隧道、_b 桥梁。
# 约定(和 Source/Forever/Framework/ForeverRoadnetFrameworkComponent.cpp 的 BuildRoadInstances 一致)：
#   沿 +X 长 5 米(x∈[-2.5,2.5])，原点在横断面中心，side0 在 UE 的 +Y。两侧分界线在 y=-(W0-W1)/2，每侧从分界线往外
#   依次是车行道、停车道、人行道。路面顶 10cm，人行道顶 20cm(路缘高 10cm)，标线高出路面 4mm。
#   普通版：人行道 = 路缘石 0.25 米 + 绿化带(到 2 米，行道树和路灯在这里) + 铺装。
#   _t：没有绿化带，人行道离路缘 0.5 米处一道钢护栏；两侧墙(厚 0.3 米，在横断面里面)，顶板顶面 10 米；
#       顶棚下每个方向的车道正中每节一盏 1.5 米长的常亮灯具(自发光，不放真光源)。
#   _b：没有绿化带，路面下 1.2 米厚桥面板(DECK_DEPTH，桥墩墩顶在链中线高度，埋在板里)；两侧外缘有人行道的是矮护墙+钢栏杆，
#       没有人行道的是混凝土防撞墙。
# 用法：python make_road_units.py <输出目录>     写 <名字>.glb 和 road_units.json(名字 -> 材质槽、包围盒)
import itertools
import json
import os
import struct
import sys

import numpy as np

LANE = 5.0
HALF_L = 2.5
ROAD_TOP = 0.10
WALK_TOP = 0.20
LINE_H = 0.004
LINE_W = 0.15
CURB_W = 0.25
GRASS_TO = 2.0
TUNNEL_TOP = 10.0
TUNNEL_WALL = 0.3
TUNNEL_SLAB = 0.3
TILE_TOP = 3.0
DECK_DEPTH = 1.2

# 材质槽(名字就是 UE 里的材质实例 MI_Road_<名字>，参数见 import_road_units.py)
SLOTS = ["Asphalt", "LineWhite", "LineYellow", "Curb", "Grass", "Paving", "TunnelTile", "TunnelConcrete", "Deck", "Rail", "TunnelLight"]


def combos():
    side = [(d, p, s) for d in range(4) for p in range(2) for s in range(2) if not (d == 0 and p == 1)]
    out = []
    for a, b in itertools.product(side, side):
        if a[0] == 0 and b[0] == 0:
            continue
        out.append(a + b)
    return out


class Mesh:
    def __init__(self):
        self.parts = {k: [] for k in SLOTS}

    def box(self, mat, x0, x1, y0, y1, z0, z1):
        if x1 - x0 < 1e-6 or y1 - y0 < 1e-6 or z1 - z0 < 1e-6:
            return
        self.parts[mat].append((x0, x1, y0, y1, z0, z1))


# 一个盒子的 6 个面：(法线, 四个角)，角按从外面看逆时针(UE 坐标，左手系里换算到 glTF 时再统一检查绕向)
def box_faces(b):
    x0, x1, y0, y1, z0, z1 = b
    P = lambda x, y, z: (x, y, z)
    return [
        ((1, 0, 0), [P(x1, y0, z0), P(x1, y1, z0), P(x1, y1, z1), P(x1, y0, z1)]),
        ((-1, 0, 0), [P(x0, y1, z0), P(x0, y0, z0), P(x0, y0, z1), P(x0, y1, z1)]),
        ((0, 1, 0), [P(x1, y1, z0), P(x0, y1, z0), P(x0, y1, z1), P(x1, y1, z1)]),
        ((0, -1, 0), [P(x0, y0, z0), P(x1, y0, z0), P(x1, y0, z1), P(x0, y0, z1)]),
        ((0, 0, 1), [P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)]),
        ((0, 0, -1), [P(x0, y1, z0), P(x1, y1, z0), P(x1, y0, z0), P(x0, y0, z0)]),
    ]


def to_gltf(v):
    """UE(米) -> glTF：(x, z, y)。和家具管线一致(导入后 UE = (gx, gz, gy))。"""
    return (v[0], v[2], v[1])


def write_glb(mesh, path):
    blobs, views, accs, prims, used = [], [], [], [], []
    off = 0

    def add(arr, ctype, typ, target, bounds=False):
        nonlocal off
        b = arr.tobytes()
        b += b"\0" * ((4 - len(b) % 4) % 4)
        views.append({"buffer": 0, "byteOffset": off, "byteLength": len(b), "target": target})
        ac = {"bufferView": len(views) - 1, "componentType": ctype, "count": len(arr), "type": typ}
        if bounds:
            ac["min"], ac["max"] = arr.min(0).tolist(), arr.max(0).tolist()
        accs.append(ac)
        blobs.append(b)
        off += len(b)
        return len(accs) - 1
    lo, hi = np.full(3, 1e9), np.full(3, -1e9)
    tris = 0
    for name in SLOTS:
        boxes = mesh.parts[name]
        if not boxes:
            continue
        pos, nrm, idx = [], [], []
        for b in boxes:
            for n, quad in box_faces(b):
                g = [np.array(to_gltf(c), np.float32) for c in quad]
                gn = np.array(to_gltf(n), np.float32)
                base = len(pos)
                for c in g:
                    pos.append(c)
                    nrm.append(gn)
                for t in ((0, 1, 2), (0, 2, 3)):
                    a, b_, c = (g[i] for i in t)
                    if np.dot(np.cross(b_ - a, c - a), gn) < 0:   # glTF 正面逆时针
                        t = (t[0], t[2], t[1])
                    idx += [base + t[0], base + t[1], base + t[2]]
        pos = np.array(pos, np.float32)
        nrm = np.array(nrm, np.float32)
        uv = np.zeros((len(pos), 2), np.float32)              # 材质按世界坐标铺，不用网格 UV
        idx = np.array(idx, np.uint32)
        tris += len(idx) // 3
        ue = pos[:, [0, 2, 1]]
        lo, hi = np.minimum(lo, ue.min(0)), np.maximum(hi, ue.max(0))
        used.append(name)
        prims.append({"attributes": {"POSITION": add(pos, 5126, "VEC3", 34962, bounds=True), "NORMAL": add(nrm, 5126, "VEC3", 34962), "TEXCOORD_0": add(uv, 5126, "VEC2", 34962)},
                      "indices": add(idx, 5125, "SCALAR", 34963), "material": len(used) - 1})
    name = os.path.splitext(os.path.basename(path))[0]
    gltf = {"asset": {"version": "2.0", "generator": "forever road unit"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
            "meshes": [{"name": name, "primitives": prims}], "materials": [{"name": x, "pbrMetallicRoughness": {"metallicFactor": 0.0}} for x in used],
            "buffers": [{"byteLength": off}], "bufferViews": views, "accessors": accs}
    js = json.dumps(gltf).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    body = b"".join(blobs)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(body)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(body), 0x004E4942) + body)
    return used, tris, lo, hi


def build(lanes, variant):
    """lanes=(d0,p0,s0,d1,p1,s1)，variant=''/'t'/'b'。"""
    m = Mesh()
    sides = [lanes[:3], lanes[3:]]
    widths = [LANE * sum(s) for s in sides]
    W = sum(widths)
    edge = W / 2
    b = -(widths[0] - widths[1]) / 2                          # 两侧分界线
    X0, X1 = -HALF_L, HALF_L

    def span(sign, t0, t1):
        """沿第 sign 侧(+1=side0 往 +Y，-1=side1 往 -Y)从分界线量出 t0~t1 的横向范围。"""
        a, c = b + sign * t0, b + sign * t1
        return (min(a, c), max(a, c))
    for k, (sign, (d, p, s)) in enumerate(((1, sides[0]), (-1, sides[1]))):
        road = LANE * (d + p)
        if road > 0:
            y0, y1 = span(sign, 0, road)
            m.box("Asphalt", X0, X1, y0, y1, 0.0, ROAD_TOP)
        for i in range(1, d):                                  # 同向车道之间：白虚线(3米一段，居中)
            y0, y1 = span(sign, LANE * i - LINE_W / 2, LANE * i + LINE_W / 2)
            m.box("LineWhite", -1.5, 1.5, y0, y1, ROAD_TOP, ROAD_TOP + LINE_H)
        if p and d:                                            # 停车道和车行道之间：白实线
            y0, y1 = span(sign, LANE * d - LINE_W / 2, LANE * d + LINE_W / 2)
            m.box("LineWhite", X0, X1, y0, y1, ROAD_TOP, ROAD_TOP + LINE_H)
        if s:                                                  # 人行道
            w0 = road
            y0, y1 = span(sign, w0, w0 + CURB_W)
            m.box("Curb", X0, X1, y0, y1, 0.0, WALK_TOP)
            if variant == "":
                y0, y1 = span(sign, w0 + CURB_W, w0 + GRASS_TO)
                m.box("Grass", X0, X1, y0, y1, 0.0, WALK_TOP - 0.01)
                y0, y1 = span(sign, w0 + GRASS_TO, w0 + LANE)
                m.box("Paving", X0, X1, y0, y1, 0.0, WALK_TOP)
            else:
                y0, y1 = span(sign, w0 + CURB_W, w0 + LANE)
                m.box("Paving", X0, X1, y0, y1, 0.0, WALK_TOP)
            if variant == "t":                                 # 隧道：人行道上离路缘 0.5 米的钢护栏
                yc = b + sign * (w0 + 0.5)
                for x in (-2.5 + 0.625, -0.625 + 0.0, 0.625, 2.5 - 0.625):
                    m.box("Rail", x - 0.04, x + 0.04, yc - 0.04, yc + 0.04, WALK_TOP, 1.1)
                for z in (0.6, 1.05):
                    m.box("Rail", X0, X1, yc - 0.03, yc + 0.03, z - 0.04, z + 0.04)
    if lanes[0] and lanes[3]:                                  # 对向车道之间：黄色双实线
        for sgn in (1, -1):
            y0, y1 = sorted((b + sgn * 0.05, b + sgn * (0.05 + LINE_W)))
            m.box("LineYellow", X0, X1, y0, y1, ROAD_TOP, ROAD_TOP + LINE_H)
    if variant == "t":                                         # 隧道墙(下半截墙砖)和顶板
        for sgn in (1, -1):
            y0, y1 = sorted((sgn * edge, sgn * (edge - TUNNEL_WALL)))
            m.box("TunnelTile", X0, X1, y0, y1, 0.0, TILE_TOP)
            m.box("TunnelConcrete", X0, X1, y0, y1, TILE_TOP, TUNNEL_TOP - TUNNEL_SLAB)
        m.box("TunnelConcrete", X0, X1, -edge, edge, TUNNEL_TOP - TUNNEL_SLAB, TUNNEL_TOP)
        ceil = TUNNEL_TOP - TUNNEL_SLAB                       # 顶棚灯：每个方向的车道正中，每节一盏 1.5 米长的灯具(灯罩+自发光灯面，常亮，不放真光源)
        for sign, (d, p, s) in ((1, sides[0]), (-1, sides[1])):
            if d + p == 0:
                continue
            a, c = span(sign, 0, LANE * (d + p))
            yc = (a + c) / 2
            m.box("Rail", -0.8, 0.8, yc - 0.22, yc + 0.22, ceil - 0.10, ceil)
            m.box("TunnelLight", -0.75, 0.75, yc - 0.17, yc + 0.17, ceil - 0.105, ceil - 0.10)
    if variant == "b":                                         # 桥面板 + 两侧护栏
        m.box("Deck", X0, X1, -edge, edge, -DECK_DEPTH, 0.0)
        for sgn, (d, p, s) in ((1, sides[0]), (-1, sides[1])):
            out = sgn * edge
            if s:
                y0, y1 = sorted((out, out - sgn * 0.3))
                m.box("Deck", X0, X1, y0, y1, WALK_TOP, 0.6)
                yc = out - sgn * 0.15
                for x in (-2.5 + 0.625, -0.625, 0.625, 2.5 - 0.625):
                    m.box("Rail", x - 0.035, x + 0.035, yc - 0.035, yc + 0.035, 0.6, 1.2)
                for z in (0.9, 1.2):
                    m.box("Rail", X0, X1, yc - 0.03, yc + 0.03, z - 0.03, z + 0.03)
            else:
                y0, y1 = sorted((out, out - sgn * 0.45))
                m.box("Deck", X0, X1, y0, y1, ROAD_TOP, 0.95)
    return m


def name_of(lanes, variant):
    return "default_" + "_".join(str(v) for v in lanes) + ("_" + variant if variant else "")


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    report = {}
    for lanes in combos():
        for variant in ("", "t", "b"):
            name = name_of(lanes, variant)
            used, tris, lo, hi = write_glb(build(lanes, variant), os.path.join(out, name + ".glb"))
            report[name] = {"materials": used, "triangles": tris, "min": [round(float(v), 4) for v in lo], "max": [round(float(v), 4) for v in hi]}
    json.dump(report, open(os.path.join(out, "road_units.json"), "w"), indent=1, sort_keys=True)
    print("done %d meshes, %d combos" % (len(report), len(combos())))


if __name__ == "__main__":
    main()
