# 生成全部家具/设备网格(bpy虚拟环境里跑，步骤见README.md)：
#   <out>/<名字>.glb        每件一个glb：每种材质一个primitive，带法线、UV(米)、顶点色(R遮蔽 G棱边 B高度)
#   <out>/furniture.json    名字 -> 包围盒(UE轴向，米)、三角形数、材质表、碰撞体(盒/胶囊)
#   --header <路径>         写 Source/Basic/map/room_furniture_catalog.h(布局用的尺寸表)
#   --preview <目录>        每件渲一张图；加 --hits 时另出一张叠碰撞体的
# 用法：
#   ..\bpy_env\Scripts\python.exe make_furniture.py <out> [--only 名字或前缀,...] [--family 模块,...] [--preview 目录] [--hits] [--size 像素] [--az 角 --el 角] [--header 路径]
# 只重做一部分时furniture.json按名字合并，头文件始终按全表写。
import importlib
import json
import os
import sys
import time
import traceback

import flib

FAMILIES = ["fam_home", "fam_common", "fam_office", "fam_shop", "fam_food", "fam_storage", "fam_industry", "fam_station", "fam_roof", "fam_yard", "fam_lamp"]

# 布局时按多大占地算(米，进深/宽)，和网格包围盒不一样的：遮阳伞的伞面在头顶，椅子摆在伞下，只按桌子算。
FOOTPRINT = {"ParasolTable": (1.0, 1.0)}


def arg(name, default=None):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def write_header(path, report, order):
    lines = ["#pragma once", "",
             "// 由 Tools/Internal/Furniture/make_furniture.py 生成，不要手改(改家具就改脚本再重新生成)。",
             "// 家具包围盒尺寸(米)：depth=X(前后，-X背面/+X正面)、width=Y(左右)、height=Z。资产路径 /Game/Asset/Basic/Room/Mesh/<name>。",
             "", "struct RoomFurnitureDims {", "\tconst char* name;", "\tfloat depth, width, height;", "};", "",
             "static const RoomFurnitureDims kRoomFurnitureCatalog[] = {"]
    for name in order:
        if name not in report:
            continue
        r = report[name]
        # 原点在包围盒X/Y中心、Z=底面
        depth, width = FOOTPRINT.get(name, (r["max"][0] - r["min"][0], r["max"][1] - r["min"][1]))
        lines.append('\t{ "%s", %.3ff, %.3ff, %.3ff },' % (name, depth, width, r["max"][2]))
    lines += ["};", ""]
    open(path, "w", encoding="utf-8", newline="\r\n").write("\n".join(lines))


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    wanted = arg("--family")
    only = [x for x in (arg("--only") or "").split(",") if x]
    preview = arg("--preview")
    order = []
    for fam in FAMILIES:
        if not os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)), fam + ".py")):
            continue
        before = set(flib.REGISTRY)
        importlib.import_module(fam)
        names = [n for n in flib.REGISTRY if n not in before]
        order += [(n, fam) for n in names]
    path = os.path.join(out, "furniture.json")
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
        try:
            a = flib.Asset(name)
            fn(a, **kw)
            ob, lo, hi, hits = flib.finish(a, dims)
            used, tris = flib.export_glb(ob, os.path.join(out, name + ".glb"), a.mats)
            if preview:
                os.makedirs(preview, exist_ok=True)
                flib.render(ob, hits, os.path.join(preview, name + ".png"), size=int(arg("--size", 420)), azimuth=float(arg("--az", 32)), elevation=float(arg("--el", 18)))
                if "--hits" in sys.argv:
                    flib.render(ob, hits, os.path.join(preview, name + "_hit.png"), samples=24, show_hits=True)
        except Exception:
            traceback.print_exc()
            failed.append(name)
            flib.clear_blocks()
            continue
        # 写成UE轴向(Y取反)，包围盒和碰撞体都是
        report[name] = {"min": [round(float(lo[0]), 4), round(float(-hi[1]), 4), round(float(lo[2]), 4)], "max": [round(float(hi[0]), 4), round(float(-lo[1]), 4), round(float(hi[2]), 4)],
                        "triangles": tris, "materials": used, "collision": hits}
        flib.clear_blocks()
        print("%-24s tris=%6d mats=%2d hits=%d size=(%.2f, %.2f, %.2f) %.1fs" % (name, tris, len(used), len(hits), hi[0] - lo[0], hi[1] - lo[1], hi[2], time.time() - t), flush=True)
        json.dump(report, open(path, "w"), indent=1, sort_keys=True)
    known = [n for n, _ in order]
    if not only and not wanted:
        report = {k: v for k, v in report.items() if k in known}
        json.dump(report, open(path, "w"), indent=1, sort_keys=True)
    if arg("--header"):
        write_header(arg("--header"), report, known)
    print("done: %d registered, %d in report, total %d tris, failed %s" % (len(known), len(report), sum(r["triangles"] for r in report.values()), failed))


if __name__ == "__main__":
    main()
