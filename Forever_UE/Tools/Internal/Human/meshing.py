# 网格这一段的通用工具：读参考骨架、隐式曲面提取成网格、减面、缝合、从参考网格搬权重、摆姿势、写 GLB。
# 坐标：建模空间 M = UE 网格空间的 (x, -y, z)/100，单位米，右手系，+Z 上，人脸朝 -Y，左手边是 +X。
import json
import math
import os
import struct

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree
from skimage import measure

import sdf

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.abspath(os.path.join(HERE, "..", "..", "..", "Saved", "Human", "ref"))


# ---------------------------------------------------------------------------- 参考骨架
def quat_matrix(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


class Skeleton:
    """参考骨架(dump_reference.py 从 UE 导出的 JSON)。names 按 UE 的骨骼顺序；J[名字]=关节在 M 空间的位置(米)。"""

    def __init__(self, name):
        info = json.load(open(os.path.join(REF, name + ".json")))
        self.bones = info["bones"]
        self.names = [b["name"] for b in self.bones]
        self.parent = [self.names.index(b["parent"]) if b["parent"] in self.names else -1 for b in self.bones]
        self.J = {b["name"]: np.array([b["global"]["t"][0], -b["global"]["t"][1], b["global"]["t"][2]]) / 100.0 for b in self.bones}
        z = np.load(os.path.join(REF, name + ".npz"))
        self.ref_v, self.ref_tri, self.ref_W = z["v"].astype(np.float64), z["tri"], z["W"]

    def gltf_nodes(self):
        """每根骨骼在 glTF 坐标(= UE 的 (x, z, y)/100)里的局部平移、旋转四元数，和全局矩阵。"""
        S = np.array([[1, 0, 0], [0, 0, 1], [0, 1, 0]], float)
        out = []
        for b in self.bones:
            loc, glo = b["local"], b["global"]
            R = S @ quat_matrix(loc["q"]) @ S
            t = S @ np.array(loc["t"]) / 100.0
            G = np.eye(4)
            G[:3, :3] = S @ quat_matrix(glo["q"]) @ S
            G[:3, 3] = S @ np.array(glo["t"]) / 100.0
            out.append((t, matrix_quat(R), G))
        return out


def matrix_quat(R):
    tr = R[0, 0] + R[1, 1] + R[2, 2]
    if tr > 0:
        s = math.sqrt(tr + 1.0) * 2
        q = [(R[2, 1] - R[1, 2]) / s, (R[0, 2] - R[2, 0]) / s, (R[1, 0] - R[0, 1]) / s, 0.25 * s]
    elif R[0, 0] > R[1, 1] and R[0, 0] > R[2, 2]:
        s = math.sqrt(1.0 + R[0, 0] - R[1, 1] - R[2, 2]) * 2
        q = [0.25 * s, (R[0, 1] + R[1, 0]) / s, (R[0, 2] + R[2, 0]) / s, (R[2, 1] - R[1, 2]) / s]
    elif R[1, 1] > R[2, 2]:
        s = math.sqrt(1.0 + R[1, 1] - R[0, 0] - R[2, 2]) * 2
        q = [(R[0, 1] + R[1, 0]) / s, 0.25 * s, (R[1, 2] + R[2, 1]) / s, (R[0, 2] - R[2, 0]) / s]
    else:
        s = math.sqrt(1.0 + R[2, 2] - R[0, 0] - R[1, 1]) * 2
        q = [(R[0, 2] + R[2, 0]) / s, (R[1, 2] + R[2, 1]) / s, 0.25 * s, (R[1, 0] - R[0, 1]) / s]
    return q


# ---------------------------------------------------------------------------- 提取
def extract(half, lo, hi, step, z_top=None, z_bottom=None):
    """half=只定义了 x>=0 一半的形状。在 [lo, hi] 里提取网格(左右镜像)。z_top/z_bottom 给了就让最上/最下一层采样正好落在这个高度
    (网格在那里开口，开口的边在这个平面上，用来和另一块缝合)。返回 (顶点, 三角形)。"""
    nx = int(math.ceil(hi[0] / step)) + 1
    ny = int(math.ceil((hi[1] - lo[1]) / step)) + 1
    if z_top is not None:
        nz = int(math.ceil((z_top - lo[2]) / step)) + 1
        z0 = z_top - (nz - 1) * step
    else:
        z0 = z_bottom if z_bottom is not None else lo[2]
        nz = int(math.ceil((hi[2] - z0) / step)) + 1
    F = sdf.grid_eval(half, (0.0, lo[1], z0), step, (nx, ny, nz))
    full = np.concatenate([F[:0:-1], F], axis=0)
    del F
    v, f, _, _ = measure.marching_cubes(full, 0.0, spacing=(step, step, step))
    v = v + np.array([-(nx - 1) * step, lo[1], z0])
    f = f.astype(np.int32)
    a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    if np.einsum("ij,ij->i", a, np.cross(b, c)).sum() < 0:
        f = f[:, ::-1].copy()
    return v, f


def to_blender(v, f, name="tmp"):
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(v))
    me.vertices.foreach_set("co", np.asarray(v, np.float32).ravel())
    me.loops.add(len(f) * 3)
    me.polygons.add(len(f))
    me.polygons.foreach_set("loop_start", np.arange(len(f), dtype=np.int32) * 3)
    me.loops.foreach_set("vertex_index", np.asarray(f, np.int32).ravel())
    me.update()
    me.validate()
    return me


def from_blender(me):
    n = len(me.vertices)
    v = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", v)
    me.calc_loop_triangles()
    t = np.empty(len(me.loop_triangles) * 3, np.int32)
    me.loop_triangles.foreach_get("vertices", t)
    return v.reshape(-1, 3).astype(np.float64), t.reshape(-1, 3)


def decimate(v, f, target, weights=None):
    """用 Blender 的塌边减面减到大约 target 个三角形。weights=每个顶点 0~1，越大越不容易被减掉。"""
    me = to_blender(v, f)
    ob = bpy.data.objects.new("tmp", me)
    bpy.context.scene.collection.objects.link(ob)
    mod = ob.modifiers.new("d", "DECIMATE")
    mod.ratio = min(1.0, target / max(len(f), 1))
    if weights is not None:
        g = ob.vertex_groups.new(name="keep")
        w = np.asarray(weights, float)
        for lvl in np.unique(np.round(w, 1)):
            g.add(np.nonzero(np.round(w, 1) == lvl)[0].tolist(), float(lvl), "REPLACE")
        mod.vertex_group = "keep"
        mod.invert_vertex_group = True
        mod.vertex_group_factor = 4.0
    dg = bpy.context.evaluated_depsgraph_get()
    ev = ob.evaluated_get(dg)
    out = from_blender(ev.to_mesh())
    ev.to_mesh_clear()
    bpy.data.objects.remove(ob)
    bpy.data.meshes.remove(me)
    return out


def boundary_loops(f):
    """开口的边按首尾相接串成环，返回 [顶点下标列表]。"""
    e = np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]])
    key = np.sort(e, axis=1)
    _, inv, cnt = np.unique(key, axis=0, return_inverse=True, return_counts=True)
    be = e[cnt[inv] == 1]
    nxt = {int(a): int(b) for a, b in be}
    loops = []
    while nxt:
        start = next(iter(nxt))
        loop, cur = [], start
        while cur in nxt:
            loop.append(cur)
            cur = nxt.pop(cur)
        loops.append(loop)
    return loops


def zipper(va, la, vb, lb, offset_b):
    """把同一平面上绕同一条曲线的两个开口环缝起来(按绕中心的角度交替前进)。返回三角形(b 的下标加 offset_b)。"""
    c = (va[la].mean(0) + vb[lb].mean(0)) / 2

    def ang(v, loop):
        a = np.arctan2(v[loop, 1] - c[1], v[loop, 0] - c[0])
        order = np.argsort(a)
        return np.asarray(loop)[order], a[order]
    ia, aa = ang(va, la)
    ib, ab = ang(vb, lb)
    ib = ib + offset_b
    na, nb = len(ia), len(ib)
    tris = []
    i = j = 0
    while i < na or j < nb:
        an = aa[(i + 1) % na] + (2 * math.pi if i + 1 >= na else 0) if i < na else 1e9
        bn = ab[(j + 1) % nb] + (2 * math.pi if j + 1 >= nb else 0) if j < nb else 1e9
        if an <= bn:
            tris.append((ia[i % na], ia[(i + 1) % na], ib[j % nb]))
            i += 1
        else:
            tris.append((ib[j % nb], ia[i % na], ib[(j + 1) % nb]))
            j += 1
    return np.array(tris, np.int32)


def orient_like(v, tris, normals):
    """把三角形的绕向翻成和顶点法线一致。"""
    n = np.cross(v[tris[:, 1]] - v[tris[:, 0]], v[tris[:, 2]] - v[tris[:, 0]])
    ref = normals[tris].sum(1)
    flip = np.einsum("ij,ij->i", n, ref) < 0
    tris[flip] = tris[flip][:, ::-1]
    return tris


# ---------------------------------------------------------------------------- 权重
def transfer_weights(skel, v):
    """每个顶点取参考网格上最近的点，按重心坐标插值它的权重。左右两半分开找(腿内侧不会找到另一条腿上去)。"""
    rv, rt, rW = skel.ref_v, skel.ref_tri, skel.ref_W
    cx = rv[rt, 0].mean(1)
    trees = {}
    for side, sel in (("l", cx > -0.004), ("r", cx < 0.004)):
        idx = np.nonzero(sel)[0]
        trees[side] = (BVHTree.FromPolygons(rv.tolist(), rt[idx].tolist()), idx)
    W = np.zeros((len(v), rW.shape[1]), np.float32)
    for i, p in enumerate(v):
        tree, idx = trees["l" if p[0] >= 0 else "r"]
        loc, _, fi, _ = tree.find_nearest(p.tolist())
        tri = rt[idx[fi]]
        a, b, c = rv[tri]
        q = np.array(loc)
        v0, v1, v2 = b - a, c - a, q - a
        d00, d01, d11, d20, d21 = v0 @ v0, v0 @ v1, v1 @ v1, v2 @ v0, v2 @ v1
        den = d00 * d11 - d01 * d01
        bv = (d11 * d20 - d01 * d21) / den if abs(den) > 1e-18 else 0.0
        bw = (d00 * d21 - d01 * d20) / den if abs(den) > 1e-18 else 0.0
        bary = np.clip([1 - bv - bw, bv, bw], 0, 1)
        W[i] = (bary[:, None] * rW[tri]).sum(0) / bary.sum()
    return W


def smooth_weights(W, f, iters=2, mix=0.5):
    e = np.unique(np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), axis=1), axis=0)
    deg = np.zeros(len(W), np.float32)
    np.add.at(deg, e[:, 0], 1)
    np.add.at(deg, e[:, 1], 1)
    for _ in range(iters):
        acc = np.zeros_like(W)
        np.add.at(acc, e[:, 0], W[e[:, 1]])
        np.add.at(acc, e[:, 1], W[e[:, 0]])
        W = W * (1 - mix) + mix * acc / np.maximum(deg, 1)[:, None]
    return W


def prune_weights(W, k=4):
    idx = np.argsort(-W, axis=1)[:, :k]
    w = np.take_along_axis(W, idx, 1)
    w = w / w.sum(1, keepdims=True)
    return idx.astype(np.uint16), w.astype(np.float32)


def pose(skel, v, idx, w, rots):
    """线性混合蒙皮摆个姿势给预览看。rots = {骨骼名: (绕世界轴的 3x3 旋转)}，绕各自的关节转，子骨骼跟着走。"""
    n = len(skel.names)
    M = [np.eye(4) for _ in range(n)]
    for i in range(n):
        name = skel.names[i]
        base = M[skel.parent[i]] if skel.parent[i] >= 0 else np.eye(4)
        if name in rots:
            j = skel.J[name]
            T = np.eye(4)
            T[:3, :3] = rots[name]
            T[:3, 3] = j - rots[name] @ j
            M[i] = base @ T
        else:
            M[i] = base
    M = np.array(M)
    vh = np.concatenate([v, np.ones((len(v), 1))], 1)
    out = np.zeros((len(v), 3))
    for k in range(idx.shape[1]):
        out += w[:, k:k + 1] * np.einsum("nij,nj->ni", M[idx[:, k]], vh)[:, :3]
    return out


def rot(axis, deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    x, y, z = np.asarray(axis, float) / np.linalg.norm(axis)
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


# ---------------------------------------------------------------------------- GLB
def write_glb(path, skel, name, sections, morph_names):
    """sections = [dict(name=材质槽名, pos, nrm, uv, joints(n,4), weights(n,4), tri, morphs=[位移数组...])]，全在 M 空间。
    骨骼节点照参考骨架原样写(名字、层级、局部变换)，导进 UE 后和 SK_Mannequin 一致。"""
    def g(p):          # M -> glTF：(x, z, -y)
        p = np.asarray(p, np.float32)
        return np.stack([p[:, 0], p[:, 2], -p[:, 1]], 1)
    blobs, views, accs, off = [], [], [], 0

    def add(arr, ctype, typ, target=None, bounds=False):
        nonlocal off
        b = arr.tobytes()
        b += b"\0" * ((4 - len(b) % 4) % 4)
        view = {"buffer": 0, "byteOffset": off, "byteLength": len(b)}
        if target:
            view["target"] = target
        views.append(view)
        ac = {"bufferView": len(views) - 1, "componentType": ctype, "count": len(arr), "type": typ}
        if bounds:
            ac["min"], ac["max"] = arr.min(0).tolist(), arr.max(0).tolist()
        accs.append(ac)
        blobs.append(b)
        off += len(b)
        return len(accs) - 1
    prims = []
    for s in sections:
        attrs = {"POSITION": add(g(s["pos"]), 5126, "VEC3", 34962, True), "NORMAL": add(g(s["nrm"]), 5126, "VEC3", 34962),
                 "TEXCOORD_0": add(np.asarray(s["uv"], np.float32), 5126, "VEC2", 34962),
                 "JOINTS_0": add(np.asarray(s["joints"], np.uint16), 5123, "VEC4", 34962), "WEIGHTS_0": add(np.asarray(s["weights"], np.float32), 5126, "VEC4", 34962)}
        targets = [{"POSITION": add(g(m), 5126, "VEC3", 34962, True)} for m in s["morphs"]]
        prim = {"attributes": attrs, "indices": add(np.asarray(s["tri"], np.uint32).reshape(-1), 5125, "SCALAR", 34963), "material": len(prims)}
        if targets:
            prim["targets"] = targets
        prims.append(prim)
    nodes = []
    info = skel.gltf_nodes()
    for i, (t, q, _) in enumerate(info):
        nodes.append({"name": skel.names[i], "translation": [float(x) for x in t], "rotation": [float(x) for x in q]})
    for i, p in enumerate(skel.parent):
        if p >= 0:
            nodes[p].setdefault("children", []).append(i)
    ibm = np.array([np.linalg.inv(G).T.reshape(-1) for _, _, G in info], np.float32)
    ibm_acc = add(ibm, 5126, "MAT4")
    roots = [i for i, p in enumerate(skel.parent) if p < 0]
    nodes.append({"mesh": 0, "skin": 0, "name": name})
    mesh = {"name": name, "primitives": prims}
    if morph_names:
        mesh["weights"] = [0.0] * len(morph_names)
        mesh["extras"] = {"targetNames": morph_names}
    gltf = {"asset": {"version": "2.0", "generator": "forever human"}, "scene": 0, "scenes": [{"nodes": roots + [len(nodes) - 1]}], "nodes": nodes,
            "meshes": [mesh], "materials": [{"name": s["name"], "pbrMetallicRoughness": {"metallicFactor": 0.0}} for s in sections],
            "skins": [{"joints": list(range(len(skel.names))), "inverseBindMatrices": ibm_acc, "skeleton": roots[0]}],
            "buffers": [{"byteLength": off}], "bufferViews": views, "accessors": accs}
    js = json.dumps(gltf).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    body = b"".join(blobs)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(body)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(body), 0x004E4942) + body)
