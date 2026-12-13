"""车灯流程第 2 步(离线，普通 Python)：从 export_vehicle_meshes.py 导出的 FBX 里挑出灯罩面，写成 Saved/VehicleLamps/<key>_lamps.json，
给 set_vehicle_lights.py 在 UE 里建灯罩静态网格(或并进火车网格)。

灯罩不是新加的几何：挑的是原模型里本来就是灯的那些面(按材质名，和/或一个空间盒子；component 模式在盒子里取整块小零件)，
复制一份往车外推一点(LAMP_OFFSET，盖在原来的灯罩玻璃外面，免得被半透明的深色玻璃挡住)，按用途分槽(Head/Tail/Red/Green，对应 MI_VehicleLamp_<槽>)。
每种车挑哪些面写在 vehicle_lamps.py 的 VEHICLES[key]["lamps"]，规则见那里的注释。

用法：
  python make_lamp_mesh.py --explore <key> [--box xmin,xmax,ymin,ymax,zmin,zmax]   列材质和零件(连通块)，找灯在哪
  python make_lamp_mesh.py [key ...]                                                按配置生成 json(不给 key = 全部有 lamps 配置的车)
坐标都是 UE 的车身本地坐标(cm，车头 +X、右 +Y、上 +Z)。
"""
import argparse
import json
import math
import os
import sys

import fbxparse
from vehicle_lamps import VEHICLES, out_dir

LAMP_OFFSET = 1.0  # cm，往车外推(法线朝里的面也往外推，见 build)


def load(key):
    """读导出的 FBX：返回 (顶点列表[UE坐标], 三角形列表[(v0,v1,v2), (n0,n1,n2), 材质名, (uv0,uv1,uv2)])。UV 取第一套。"""
    path = os.path.join(out_dir(), key + ".fbx")
    root, _ = fbxparse.parse(path)
    objects = root.first("Objects")
    materials = {m.props[0]: m.props[1].split("\x00")[0] for m in objects.find("Material")}
    models = {m.props[0]: m for m in objects.find("Model")}
    connections = [c.props for c in root.first("Connections").children if c.props[0] == "OO"]
    verts, tris = [], []
    for geom in objects.find("Geometry"):
        if not geom.first("Vertices") or geom.props[1].startswith("UCX_"):  # UCX_ 是静态网格的碰撞体
            continue
        # 几何体挂在哪个 Model 上，那个 Model 的材质按连接顺序就是材质下标。
        model_id = next((c[2] for c in connections if c[1] == geom.props[0] and c[2] in models), None)
        order = [materials[c[1]] for c in connections if c[1] in materials and c[2] == model_id]
        V = geom.first("Vertices").props[0]
        base = len(verts)
        # FBX 导出器把 UE 的 Y 取反了，翻回来。
        verts.extend((V[3 * i], -V[3 * i + 1], V[3 * i + 2]) for i in range(len(V) // 3))
        PV = geom.first("PolygonVertexIndex").props[0]
        mat_layer = geom.first("LayerElementMaterial")
        matidx = mat_layer.first("Materials").props[0] if mat_layer else [0]
        all_same = mat_layer is None or mat_layer.first("MappingInformationType").props[0] == "AllSame"
        normal_layer = geom.first("LayerElementNormal")
        N = normal_layer.first("Normals").props[0]
        by_vertex = normal_layer.first("MappingInformationType").props[0] in ("ByVertice", "ByVertex")
        nidx_node = normal_layer.first("NormalsIndex")
        nidx = nidx_node.props[0] if nidx_node else None

        uv_layer = geom.first("LayerElementUV")
        UV = uv_layer.first("UV").props[0] if uv_layer else None
        uv_by_vertex = uv_layer is not None and uv_layer.first("MappingInformationType").props[0] in ("ByVertice", "ByVertex")
        uv_idx_node = uv_layer.first("UVIndex") if uv_layer else None
        uv_idx = uv_idx_node.props[0] if uv_idx_node else None

        def uv(corner, vertex):
            if UV is None:
                return (0.0, 0.0)
            i = vertex if uv_by_vertex else (uv_idx[corner] if uv_idx else corner)
            return (UV[2 * i], UV[2 * i + 1])

        def normal(corner, vertex):
            i = vertex if by_vertex else (nidx[corner] if nidx else corner)
            return (N[3 * i], -N[3 * i + 1], N[3 * i + 2])

        cur, cur_c, corner, poly = [], [], 0, 0
        for i in PV:
            cur_c.append(corner)
            corner += 1
            cur.append(~i if i < 0 else i)
            if i < 0:
                mat = order[matidx[0 if all_same else poly]] if order else "?"
                for k in range(1, len(cur) - 1):
                    ids = (cur[0], cur[k], cur[k + 1])
                    cs = (cur_c[0], cur_c[k], cur_c[k + 1])
                    tris.append((tuple(base + v for v in ids), tuple(normal(c, v) for c, v in zip(cs, ids)), mat,
                                 tuple(uv(c, v) for c, v in zip(cs, ids))))
                cur, cur_c = [], []
                poly += 1
    return verts, tris


def centroid(verts, tri):
    p = [verts[v] for v in tri[0]]
    return tuple(sum(q[a] for q in p) / 3 for a in range(3))


def in_box(point, box):
    return box is None or all(box[2 * a] <= point[a] <= box[2 * a + 1] for a in range(3))


def bbox(points):
    return [f(p[a] for p in points) for a in range(3) for f in (min, max)]


def components(verts, tri_ids, tris):
    """按共享顶点位置(量化到 0.01cm)把三角形分成连通块。"""
    def key(v):
        p = verts[v]
        return (round(p[0], 2), round(p[1], 2), round(p[2], 2))
    parent = {}

    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    for t in tri_ids:
        k = [key(v) for v in tris[t][0]]
        for other in k[1:]:
            ra, rb = find(k[0]), find(other)
            if ra != rb:
                parent[ra] = rb
    groups = {}
    for t in tri_ids:
        groups.setdefault(find(key(tris[t][0][0])), []).append(t)
    return list(groups.values())


def fmt_box(b):
    return "x[%.0f,%.0f] y[%.0f,%.0f] z[%.0f,%.0f]" % tuple(b)


def explore(key, box):
    verts, tris = load(key)
    used = [t for t in range(len(tris)) if in_box(centroid(verts, tris[t]), box)]
    print("%s: %d verts, %d tris (%d in box), model %s" % (key, len(verts), len(tris), len(used), fmt_box(bbox(verts))))
    by_mat = {}
    for t in used:
        by_mat.setdefault(tris[t][2], []).append(t)
    for mat, ids in sorted(by_mat.items()):
        print("  material %-40s %6d tris  %s" % (mat, len(ids), fmt_box(bbox([verts[v] for t in ids for v in tris[t][0]]))))
    if box is not None:
        parts = components(verts, used, tris)
        parts.sort(key=lambda ids: -len(ids))
        print("  %d parts in box:" % len(parts))
        for ids in parts[:60]:
            mats = sorted(set(tris[t][2] for t in ids))
            print("    part %5d tris %s %s" % (len(ids), fmt_box(bbox([verts[v] for t in ids for v in tris[t][0]])), ",".join(mats)))


_textures = {}


def emission(key, name, tri):
    """三角形 UV 重心处贴图的颜色(0~1 的 RGB)。贴图是 export_vehicle_meshes.py 导出的 <key>_<name>.tga。"""
    from PIL import Image
    if (key, name) not in _textures:
        image = Image.open(os.path.join(out_dir(), "%s_%s.tga" % (key, name))).convert("RGB")
        _textures[(key, name)] = (image, image.size)
    image, (w, h) = _textures[(key, name)]
    u = sum(c[0] for c in tri[3]) / 3
    v = sum(c[1] for c in tri[3]) / 3
    x = int((u % 1.0) * w) % w
    y = int((1.0 - (v % 1.0)) * h) % h  # FBX 的 v 向上
    return tuple(c / 255.0 for c in image.getpixel((x, y)))


def face_normal(tri):
    n = [sum(c[a] for c in tri[1]) for a in range(3)]
    length = math.sqrt(sum(c * c for c in n)) or 1.0
    return [c / length for c in n]


def select(verts, tris, rule, key=None):
    """按一条规则挑三角形下标。规则字段：
    material：材质名或材质名列表(可省)；box：[xmin,xmax,ymin,ymax,zmin,zmax]，三角形重心落在里面(可省)；
    facing：[x,y,z]，只要面法线和它的夹角余弦 >= facing_min(默认 0.7)的面(比如灯具只取朝前的那面玻璃)；
    emission：[贴图名, 阈值]，只要 UV 处那张贴图(VEHICLES[key]["textures"]，导出成 <key>_<名>.tga)最亮通道 >= 阈值的面；
    parts：true 时在上面筛出的面里按连通块整块取，只要整块包围盒都在 box 里、最长边不超过 max_size 的块。
    quad：[x,y,z,宽,高,朝向]——模型里没有这种灯时(货车没有尾灯)才用：在 (x,y,z) 加一块宽(沿 Y)×高(沿 Z)的双面矩形，朝向 "+X"/"-X"。"""
    mats = rule.get("material")
    if isinstance(mats, str):
        mats = [mats]
    box = rule.get("box")
    ids = [t for t in range(len(tris)) if (mats is None or tris[t][2] in mats) and in_box(centroid(verts, tris[t]), box)]
    if rule.get("facing"):
        ids = [t for t in ids if sum(a * b for a, b in zip(face_normal(tris[t]), rule["facing"])) >= rule.get("facing_min", 0.7)]
    if rule.get("emission"):
        name, threshold = rule["emission"]
        ids = [t for t in ids if max(emission(key, name, tris[t])) >= threshold]
    if not rule.get("parts"):
        return ids
    keep = []
    for part in components(verts, ids, tris):
        b = bbox([verts[v] for t in part for v in tris[t][0]])
        size = max(b[1] - b[0], b[3] - b[2], b[5] - b[4])
        inside = box is None or (in_box((b[0], b[2], b[4]), box) and in_box((b[1], b[3], b[5]), box))
        if inside and size <= rule.get("max_size", 1e9):
            keep.extend(part)
    return keep


def build(key):
    spec = VEHICLES[key]
    verts, tris = load(key)
    slots, out = [], []
    taken = set()
    model = bbox(verts)
    center = [(model[2 * a] + model[2 * a + 1]) / 2 for a in range(3)]
    for rule in spec["lamps"]:
        slot = rule["slot"]
        if slot not in slots:
            slots.append(slot)
        if rule.get("quad"):
            # 模型里没有这种灯：加一块双面矩形(宽沿 Y、高沿 Z)，朝 +X 或 -X。
            x, y, z, w, h, facing = rule["quad"]
            n = 1.0 if facing == "+X" else -1.0
            c = [(x, y - w / 2, z - h / 2), (x, y + w / 2, z - h / 2), (x, y + w / 2, z + h / 2), (x, y - w / 2, z + h / 2)]
            for side in (n, -n):
                quad = [list(p) + [side, 0.0, 0.0] for p in c]
                order = [(0, 1, 2), (0, 2, 3)] if side * n > 0 else [(0, 2, 1), (0, 3, 2)]
                for a_, b_, c_ in order:
                    out.append({"slot": slots.index(slot), "corners": [quad[a_], quad[b_], quad[c_]]})
            print("  %s %-6s quad at (%.0f,%.0f,%.0f) %.0fx%.0f" % (key, slot, x, y, z, w, h))
            continue
        ids = [t for t in select(verts, tris, rule, key) if t not in taken]
        if not ids:
            sys.exit("%s: 规则 %s 一个面都没挑到" % (key, rule))
        taken.update(ids)
        for t in ids:
            tri, normals = tris[t][0], tris[t][1]
            # 有的模型灯罩面的法线朝里(双面材质看不出来)：按"离车身中心的方向"决定往哪边推。
            outward = [c - o for c, o in zip(centroid(verts, tris[t]), center)]
            flip = -1.0 if sum(a * b for a, b in zip(face_normal(tris[t]), outward)) < 0 else 1.0
            corners = []
            for v, n in zip(tri, normals):
                length = math.sqrt(sum(c * c for c in n)) or 1.0
                n = tuple(flip * c / length for c in n)
                p = verts[v]
                corners.append([round(p[a] + n[a] * LAMP_OFFSET, 3) for a in range(3)] + [round(c, 4) for c in n])
            out.append({"slot": slots.index(slot), "corners": corners})
        print("  %s %-6s %5d tris %s" % (key, slot, len(ids), fmt_box(bbox([verts[v] for t in ids for v in tris[t][0]]))))
    path = os.path.join(out_dir(), key + "_lamps.json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump({"slots": slots, "triangles": out}, f)
    print("%s -> %s (%d tris)" % (key, path, len(out)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("keys", nargs="*")
    ap.add_argument("--explore")
    ap.add_argument("--box")
    args = ap.parse_args()
    if args.explore:
        explore(args.explore, [float(x) for x in args.box.split(",")] if args.box else None)
        return
    keys = args.keys or [k for k, v in VEHICLES.items() if v.get("lamps")]
    for key in keys:
        build(key)


if __name__ == "__main__":
    main()
