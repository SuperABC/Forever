# 生成全部道具网格(bpy虚拟环境里跑，步骤见README.md)：
#   <out>/<名字>.glb      每件一个glb(格式同家具：每种材质一个primitive，带法线、UV(米)、顶点色)
#   <out>/props.json      名字 -> 类别、包围盒(UE轴向，米)、三角形数、材质表、碰撞体、导入选项
#   --preview <目录>      每件渲一张图(part类按真实尺寸渲，缩成单位方块之前)；加 --hits 另出一张叠碰撞体的
# 用法：
#   贴图目录 FURN_TEX 默认 Tools/Internal/Furniture/Texture
#   ..\bpy_env\Scripts\python.exe make_props.py <out> [--only 名字或前缀,...] [--family 模块,...] [--preview 目录] [--hits]
import importlib
import json
import os
import sys
import time
import traceback

sys.dont_write_bytecode = True   # 别在 Props 目录里留 __pycache__

import props  # 先于 flib：把 Furniture 目录加进 sys.path
import flib
import packed
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
# 目录里所有 mats_*.py(各类别自己登记的材质，纯 Python) 和 fam_*.py(建模)
for _f in sorted(os.listdir(HERE)):
    if _f.startswith("mats_") and _f.endswith(".py"):
        importlib.import_module(_f[:-3])
FAMILIES = ["fam_fence", "fam_traffic", "fam_parts"] + sorted(f[:-3] for f in os.listdir(HERE) if f.startswith("fam_") and f.endswith(".py") and f[:-3] not in ("fam_fence", "fam_traffic", "fam_parts"))


def arg(name, default=None):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def to_unit(ob, hits, size):
    """按真实尺寸建好的部件缩成边长1米的单位方块(原点在底面中心)。碰撞盒只能是不旋转的。"""
    w, l, h = size
    s = Matrix.Diagonal((1 / w, 1 / l, 1 / h, 1))
    ob.data.transform(s)
    ob.data.update()
    out = []
    for hit in hits:
        assert hit["kind"] == "box" and max(abs(r) for r in hit["rot"]) < 0.01, "unit part collision must be axis-aligned boxes"
        c, z = hit["center"], hit["size"]
        out.append(dict(kind="box", center=[c[0] / w, c[1] / l, c[2] / h], size=[z[0] / w, z[1] / l, z[2] / h], rot=[0, 0, 0]))
    v = flib.vertices(ob)
    return v.min(0), v.max(0), out


def plant_weights(ob):
    """植物：顶点色B = 顶点高度 ÷ 整株高度(风摆权重，树根不动、树梢摆得最大)。"""
    import numpy as np
    mesh = ob.data
    n = len(mesh.loops)
    li = np.empty(n, np.int32)
    mesh.loops.foreach_get("vertex_index", li)
    z = flib.vertices(ob)[:, 2]
    col = np.empty(n * 4, np.float32)
    mesh.color_attributes["Col"].data.foreach_get("color", col)
    col = col.reshape(-1, 4)
    col[:, 2] = np.clip(z[li] / max(float(z.max()), 1e-3), 0, 1)
    mesh.color_attributes["Col"].data.foreach_set("color", col.reshape(-1))


def tree_data(ob):
    """树(treelib.py)：把建模时记在顶点上的风摆数据写进顶点色 G(枝权重)、B(垂条权重)、A(枝相位)，叶片换成朝树冠外的统一法线；
    返回每个面角的第二套 UV = (叶权重, 叶相位)。R 仍是烘出来的遮蔽。"""
    import numpy as np
    mesh = ob.data
    n, nv = len(mesh.loops), len(mesh.vertices)
    li = np.empty(n, np.int32)
    mesh.loops.foreach_get("vertex_index", li)

    def grab(name, width=1):
        x = np.zeros(nv * width, np.float32)
        if name in mesh.attributes:
            mesh.attributes[name].data.foreach_get("vector" if width == 3 else "value", x)
        return x.reshape(-1, width) if width > 1 else x
    col = np.empty(n * 4, np.float32)
    mesh.color_attributes["Col"].data.foreach_get("color", col)
    col = col.reshape(-1, 4)
    col[:, 1], col[:, 2], col[:, 3] = np.clip(grab("wb")[li], 0, 1), np.clip(grab("wh")[li], 0, 1), np.clip(grab("wp")[li], 0, 1)
    mesh.color_attributes["Col"].data.foreach_set("color", col.reshape(-1))
    cn = grab("cn", 3)[li]
    has = np.linalg.norm(cn, axis=1) > 0.5
    nrm = np.empty(n * 3, np.float32)
    mesh.corner_normals.foreach_get("vector", nrm)
    nrm = nrm.reshape(-1, 3)
    nrm[has] = cn[has]
    mesh.normals_split_custom_set(nrm.tolist())
    return np.stack([grab("lw")[li], grab("lp")[li]], 1)


def joint_bounds(ob, a):
    """每根骨骼上绑的面的包围盒(UE轴向，米)：{骨骼名: [min3, max3]}，导入时给门扇做碰撞、核对用。"""
    import numpy as np
    mesh = ob.data
    count = len(mesh.polygons)
    bone = np.empty(count, np.int32)
    mesh.attributes["bone"].data.foreach_get("value", bone)
    start = np.empty(count, np.int32)
    mesh.polygons.foreach_get("loop_start", start)
    li = np.empty(len(mesh.loops), np.int32)
    mesh.loops.foreach_get("vertex_index", li)
    v = flib.vertices(ob)
    out = {}
    for i, (name, _, _) in enumerate(a.joints_out):
        f = start[bone == i]
        if len(f) == 0:
            continue
        p = v[li[(f[:, None] + np.arange(3)[None, :]).reshape(-1)]]
        lo, hi = p.min(0), p.max(0)
        out[name] = [[round(float(lo[0]), 4), round(float(-hi[1]), 4), round(float(lo[2]), 4)], [round(float(hi[0]), 4), round(float(-lo[1]), 4), round(float(hi[2]), 4)]]
    return out


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    wanted = arg("--family")
    only = [x for x in (arg("--only") or "").split(",") if x]
    preview = arg("--preview")
    order = []
    for fam in FAMILIES:
        if wanted and fam not in wanted.split(","):
            continue                                     # 只做指定的类别时不加载别的(别的脚本有错也不影响)
        before = set(flib.REGISTRY)
        importlib.import_module(fam)
        order += [(n, fam) for n in flib.REGISTRY if n not in before]
    path = os.path.join(out, "props.json")
    report = json.load(open(path)) if os.path.exists(path) else {}
    flib.setup_scene()
    assigner = packed.Assigner()   # 载具材质合并的编号表(packed_palette.json，只增不删)
    failed = []
    for name, fam in order:
        if wanted and fam not in wanted.split(","):
            continue
        if only and not any(name == o or name.startswith(o) for o in only):
            continue
        t = time.time()
        fn, kw, dims = flib.REGISTRY[name]
        meta = props.META[name]
        try:
            a = flib.Asset(name)
            fn(a, **kw)
            ob, lo, hi, hits = flib.finish(a, dims)
            if meta["complex"]:
                hits = []
            if preview:
                os.makedirs(preview, exist_ok=True)
                flib.render(ob, hits, os.path.join(preview, name + ".png"), size=int(arg("--size", 420)), azimuth=float(arg("--az", 32)), elevation=float(arg("--el", 18)))
                if "--hits" in sys.argv:
                    flib.render(ob, hits, os.path.join(preview, name + "_hit.png"), samples=24, show_hits=True)
            if meta["unit"]:
                size = meta["unit"]
                # 宽、长必须铺满(差不超过3cm)，底在0；高度方向允许超出(栏杆伸进上一层、轿厢只占下面一截)
                if max(abs(lo[0] + size[0] / 2), abs(hi[0] - size[0] / 2), abs(lo[1] + size[1] / 2), abs(hi[1] - size[1] / 2), abs(lo[2])) > 0.03:
                    raise RuntimeError("%s bounds %s..%s do not fit unit size %s" % (name, lo, hi, size))
                lo, hi, hits = to_unit(ob, hits, size)
            if props.KINDS[meta["kind"]]["master"] == "foliage":
                plant_weights(ob)
            uv1 = tree_data(ob) if props.KINDS[meta["kind"]]["master"] == "tree" else None
            skeletal = props.KINDS[meta["kind"]].get("skeletal", False)
            bone_bounds = joint_bounds(ob, a) if skeletal else {}
            assert skeletal or len(a.joints) == 1, name + ": joints on a static mesh (use a skeletal kind)"
            pack = (assigner, packed.PACKED_SLOT) if props.KINDS[meta["kind"]].get("packed") else None
            pack_area = {}
            used, tris = flib.export_glb(ob, os.path.join(out, name + ".glb"), a.mats, a.joints_out if skeletal else None, pack, pack_area, uv1=uv1)
            assigner.commit()
        except Exception:
            traceback.print_exc()
            failed.append(name)
            flib.clear_blocks()
            continue
        report[name] = {"kind": meta["kind"], "unit": bool(meta["unit"]), "complex": meta["complex"], "nanite": meta["nanite"],
                        "min": [round(float(lo[0]), 4), round(float(-hi[1]), 4), round(float(lo[2]), 4)], "max": [round(float(hi[0]), 4), round(float(-lo[1]), 4), round(float(hi[2]), 4)],
                        "triangles": tris, "materials": used, "collision": hits, "skeletal": skeletal,
                        "joints": [dict(name=n, parent=p, pos=[round(q[0], 4), round(-q[1], 4), round(q[2], 4)]) for n, p, q in a.joints_out] if skeletal else [],
                        "bone_bounds": bone_bounds, "packed_area": pack_area,
                        "sockets": [dict(name=k["name"], pos=[round(k["pos"][0], 4), round(-k["pos"][1], 4), round(k["pos"][2], 4)], rot=k["rot"]) for k in a.sockets_out]}
        flib.clear_blocks()
        print("%-30s %-8s tris=%6d mats=%2d hits=%3d size=(%.2f, %.2f, %.2f) %.1fs" % (name, meta["kind"], tris, len(used), len(hits), hi[0] - lo[0], hi[1] - lo[1], hi[2], time.time() - t), flush=True)
        json.dump(report, open(path, "w"), indent=1, sort_keys=True)
    known = [n for n, _ in order]
    if not only and not wanted:
        report = {k: v for k, v in report.items() if k in known}
        json.dump(report, open(path, "w"), indent=1, sort_keys=True)
    print("done: %d registered, %d in report, failed %s" % (len(known), len(report), failed))


if __name__ == "__main__":
    main()
