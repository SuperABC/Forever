# 生成全部道具网格(bpy虚拟环境里跑，步骤见README.md)：
#   <out>/<名字>.glb      每件一个glb(格式同家具：每种材质一个primitive，带法线、UV(米)、顶点色)
#   <out>/props.json      名字 -> 类别、包围盒(UE轴向，米)、三角形数、材质表、碰撞体、导入选项
#   --preview <目录>      每件渲一张图(part类按真实尺寸渲，缩成单位方块之前)；加 --hits 另出一张叠碰撞体的
# 用法：
#   set FURN_TEX=C:/Workspace/furn_work/Texture
#   C:\Workspace\bpy_env\Scripts\python.exe make_props.py <out> [--only 名字或前缀,...] [--family 模块,...] [--preview 目录] [--hits]
import importlib
import json
import os
import sys
import time
import traceback

import props  # 先于 flib：把 Furniture 目录加进 sys.path
import flib
from mathutils import Matrix, Vector

FAMILIES = ["fam_fence", "fam_traffic", "fam_parts"]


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


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    wanted = arg("--family")
    only = [x for x in (arg("--only") or "").split(",") if x]
    preview = arg("--preview")
    order = []
    for fam in FAMILIES:
        before = set(flib.REGISTRY)
        importlib.import_module(fam)
        order += [(n, fam) for n in flib.REGISTRY if n not in before]
    path = os.path.join(out, "props.json")
    report = json.load(open(path)) if os.path.exists(path) else {}
    flib.setup_scene()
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
            used, tris = flib.export_glb(ob, os.path.join(out, name + ".glb"), a.mats)
        except Exception:
            traceback.print_exc()
            failed.append(name)
            flib.clear_blocks()
            continue
        report[name] = {"kind": meta["kind"], "unit": bool(meta["unit"]), "complex": meta["complex"], "nanite": meta["nanite"],
                        "min": [round(float(lo[0]), 4), round(float(-hi[1]), 4), round(float(lo[2]), 4)], "max": [round(float(hi[0]), 4), round(float(-lo[1]), 4), round(float(hi[2]), 4)],
                        "triangles": tris, "materials": used, "collision": hits}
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
