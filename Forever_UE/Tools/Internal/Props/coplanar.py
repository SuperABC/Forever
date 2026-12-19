# 找"同向、离得近、互相盖住"的面：不同岛(不同部件)、法线同向、沿法线间距 < 门槛，而且投影后互相重叠。
# 门槛按真实尺寸给(楼梯会缩成单位方块再按层高拉伸，所以门槛放宽到 1.5 厘米)。
# 用法：TH=<门槛米> ONLY=<名字,...> ../bpy_env/Scripts/python.exe coplanar.py -- <fam模块...>
import sys, collections, os
HERE_PROPS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE_PROPS)
sys.path.insert(0, os.path.join(HERE_PROPS, "..", "Furniture"))
import props, flib, importlib
for _f in sorted(os.listdir(HERE_PROPS)):
    if _f.startswith("mats_") and _f.endswith(".py"): importlib.import_module(_f[:-3])
from mathutils.bvhtree import BVHTree
fams = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["fam_parts"]
for m in fams: importlib.import_module(m)
flib.setup_scene()
TH = float(os.environ.get("TH", "0.004"))
import os
DEBUG = os.environ.get('DBG')
ONLY = os.environ.get('ONLY')
total = 0
for n, (fn, kw, d) in flib.REGISTRY.items():
    if fn.__module__ not in fams and getattr(fn, "__wrapped_module__", None) not in fams:
        pass
    if ONLY and n not in ONLY.split(','): continue
    a = flib.Asset(n); fn(a, **kw); bm = a.bm
    bm.faces.ensure_lookup_table(); bm.faces.index_update(); bm.normal_update()
    isl = {}; k = 0
    for f in bm.faces:
        if f.index in isl: continue
        st = [f]; isl[f.index] = k
        while st:
            g = st.pop()
            for e in g.edges:
                for h in e.link_faces:
                    if h.index not in isl: isl[h.index] = k; st.append(h)
        k += 1
    t = BVHTree.FromBMesh(bm)
    c = collections.Counter()
    for f in bm.faces:
        if f.calc_area() < 1e-4: continue
        p = f.calc_center_median()
        # 沿法线往外 TH 以内有没有别的岛的同向面盖着(射线打到的面朝向相同=两层叠着)
        for sgn in (1, -1):
            hit = t.ray_cast(p + f.normal * 1e-5 * sgn, f.normal * sgn, TH)
            if hit[0] is None: continue
            i = hit[2]
            if isl[i] != isl[f.index] and bm.faces[i].normal.dot(f.normal) > 0.999:
                key = tuple(sorted((a.mats[f.material_index], a.mats[bm.faces[i].material_index])))
                if c[key] == 0 and DEBUG: print("   ", key, "at", tuple(round(v, 3) for v in p), "n", tuple(round(v, 2) for v in f.normal), "d", round(hit[3], 4), a.mats[f.material_index], "->", a.mats[bm.faces[i].material_index])
                c[key] += 1
    if c:
        total += 1
        print("!!", n, dict(c.most_common(6)))
print("checked", len(flib.REGISTRY), "bad", total)
