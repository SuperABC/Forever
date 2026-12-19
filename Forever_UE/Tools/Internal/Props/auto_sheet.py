# 新私家车(fam_auto.py)的六视图拼图，调外形时用：..\bpy_env\Scripts\python.exe auto_sheet.py <Name> <输出目录> [每格像素] ["方位角,仰角;..."]
# 环境变量：AUTO_PAINT=AutoPaintSilver 临时换浅色车漆看形体；SAMPLES=采样数(默认 96)。灯罩并进车身一起渲染。
import importlib, os, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import props, flib
for f in sorted(os.listdir(HERE)):
    if f.startswith("mats_") and f.endswith(".py"):
        importlib.import_module(f[:-3])
import fam_auto
from PIL import Image
name, out = sys.argv[1], sys.argv[2]
size = int(sys.argv[3]) if len(sys.argv) > 3 else 440
views = [(35, 16), (90, 3), (148, 14), (0, 4), (180, 6), (60, 60)] if len(sys.argv) < 5 else [tuple(float(v) for v in a.split(",")) for a in sys.argv[4].split(";")]
os.makedirs(out, exist_ok=True)
flib.setup_scene()
t = time.time()
a = flib.Asset("SKM_Car_" + name)
fn, kw, dims = flib.REGISTRY["SKM_Car_" + name]
fn(a, **kw)
al = flib.Asset("SM_Car_%s_Lamps" % name)
flib.REGISTRY["SM_Car_%s_Lamps" % name][0](al)
nl = len(al.bm.faces)
import bpy
tmp = bpy.data.meshes.new("t")
idx = {i: a.mat_index(m) for i, m in enumerate(al.mats)}
for f in al.bm.faces: f.material_index = idx[f.material_index]
al.bm.to_mesh(tmp); a.bm.from_mesh(tmp)
ob, lo, hi, hits = flib.finish(a, dims)
tris = len(ob.data.polygons)
print("TRIS %s %d (lamps %d) size %s  %.1fs" % (name, tris, nl, [round(float(v), 2) for v in hi - lo], time.time() - t), flush=True)
ims = []
for n, (az, el) in enumerate(views):
    p = os.path.join(out, "%s_%d.png" % (name, n))
    flib.render(ob, hits, p, size=size, samples=int(os.environ.get("SAMPLES", 96)), azimuth=az, elevation=el)
    ims.append(Image.open(p).convert("RGB"))
cols = 3 if len(ims) > 2 else len(ims)
rows = (len(ims) + cols - 1) // cols
sheet = Image.new("RGB", (cols * size, rows * size))
for n, im in enumerate(ims):
    sheet.paste(im, ((n % cols) * size, (n // cols) * size))
sheet.save(os.path.join(out, name + "_sheet.jpg"), quality=88)
