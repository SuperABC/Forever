"""UE导出的静态网格FBX -> 带蒙皮的glb(root + 4根Phys_Wheel_*)。

车轮的识别全靠材质+连通性，不手选：
  1. 轮毂(Wheel材质)/轮胎(Tire材质)的面按顶点位置做连通分块；
  2. Tire块里直径最大的是真轮胎；离地的那个(底部明显高于最低点)是备胎，留在root上；
  3. 触地的轮胎按(前后,左右)归到四根轮骨，后桥双胎共用一根(骨骼放在两胎中间)；
  4. 轮毂等小块归最近的轮胎；其它材质落在轮子圆柱里的面(制动鼓/轴头)也跟着转。
朝向：车头方向由Radiator/Headlight材质的位置判断，整体旋转成车头+X，原点放在车身中心的地面上。
"""
import argparse, collections, json, math, struct, sys
from array import array
import fbxparse

ap = argparse.ArgumentParser()
ap.add_argument('src'); ap.add_argument('out')
ap.add_argument('--mesh', default='zil_130_body_lowpoly')
ap.add_argument('--hub-mat', default='ZIL130_Wheel')
ap.add_argument('--tire-mat', default='ZIL130_Tire')
ap.add_argument('--front-mats', default='ZIL130_Radiator,ZIL130_Headlight')
ap.add_argument('--drop-in-wheel', default='', help='逗号分隔的材质名：落在轮子圆柱里的这些材质的面直接删除')
ap.add_argument('--forward', default='auto', help='auto 或 +X/-X/+Y/-Y(UE坐标下车头方向)')
ap.add_argument('--no-recenter', action='store_true', help='不重新定原点/朝向(保持UE里的坐标)')
ap.add_argument('--body-lift', type=float, default=0.0, help='抬高底盘：车身(root上的面)相对轮子抬高，单位是轮子直径的倍数(前后轮直径取平均)，如0.25')
ap.add_argument('--drop-mats', default='', help='逗号分隔的材质名：这些材质的面全部删除(比如模型自带的地面阴影片)')
ap.add_argument('--wheel-bones', default='',
                help='源FBX是骨骼网格时，用4个轮子骨骼名(逗号分隔，顺序无关)认轮子：蒙皮到该骨骼或其子骨骼的面就是这个轮子。'
                     '给了就不再按--hub-mat/--tire-mat认轮子(适合轮胎和车身同材质的模型)')
ap.add_argument('--whole-parts', action='store_true', help='按顶点连通块整块决定零件挂轮子还是车身，不会把一个零件拆到两根骨骼上')
ap.add_argument('--straighten-front', action='store_true', help='模型的前轮是打方向的状态：把前轮(含轮毂、刹车等落在轮子里的面)绕竖直轴转回正向')
args = ap.parse_args()

root, ver = fbxparse.parse(args.src)
obj = root.first('Objects')
geoms = obj.find('Geometry')
geom = next((g for g in geoms if g.props[1].startswith(args.mesh + '\x00')), geoms[0])
models = obj.find('Model')
model = next((m for m in models if m.props[1].startswith(args.mesh + '\x00') and m.props[2] == 'Mesh'), None)  # 骨骼网格FBX里还有个同名的Null
V = geom.first('Vertices').props[0]
PV = geom.first('PolygonVertexIndex').props[0]
mats_by_id = {m.props[0]: m.props[1].split('\x00')[0] for m in obj.find('Material')}
order = []
for c in root.first('Connections').children:
    if c.props[0] == 'OO' and c.props[1] in mats_by_id and (model is None or c.props[2] == model.props[0]):
        order.append(mats_by_id[c.props[1]])
matidx = geom.first('LayerElementMaterial').first('Materials').props[0]
# 法线/UV可能按多边形角(ByPolygonVertex，UE导出静态网格)或按控制点(ByVertice，UE导出骨骼网格)存
normal_le = geom.first('LayerElementNormal')
normals = normal_le.first('Normals').props[0]
normals_by_vertex = normal_le.first('MappingInformationType').props[0] in ('ByVertice', 'ByVertex')
uv_layers = []   # (UV, UVIndex或None, 是否按控制点)
for le in geom.find('LayerElementUV')[:3]:
    uvi = le.first('UVIndex')
    uv_layers.append((le.first('UV').props[0], uvi.props[0] if uvi else None, le.first('MappingInformationType').props[0] in ('ByVertice', 'ByVertex')))

# ---- 多边形 -> 三角形(扇形剖分)，保留每个角在PolygonVertex里的序号(法线/UV按它索引) ----
polys, cur, cur_c = [], [], []
tri_mat = []
corner = 0
poly_i = 0
tris = []   # [(v0,v1,v2),(c0,c1,c2),mat]
for i in PV:
    cur_c.append(corner); corner += 1
    if i < 0:
        cur.append(~i)
        for k in range(1, len(cur) - 1):
            tris.append(((cur[0], cur[k], cur[k + 1]), (cur_c[0], cur_c[k], cur_c[k + 1]), matidx[poly_i]))
        cur, cur_c = [], []
        poly_i += 1
    else:
        cur.append(i)
print('mesh', args.mesh, 'verts', len(V) // 3, 'polys', poly_i, 'tris', len(tris))
print('materials', order)
drop_all = set(m for m in args.drop_mats.split(',') if m)
if drop_all:
    before = len(tris)
    tris = [t for t in tris if order[t[2]] not in drop_all]
    print('dropped by --drop-mats:', before - len(tris), 'tris')
used_verts = sorted(set(v for t in tris for v in t[0]))   # 包围盒/原点只按留下的面算

# ---- UE坐标：FBX的y是UE的-y(UE导出时翻转) ----
def ue(i):
    return (V[3 * i], -V[3 * i + 1], V[3 * i + 2])

xs = [V[3 * i] for i in used_verts]
ys = [-V[3 * i + 1] for i in used_verts]
zs = [V[3 * i + 2] for i in used_verts]
bb = (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs))
print('UE bbox x[%.1f,%.1f] y[%.1f,%.1f] z[%.1f,%.1f]' % bb)

def tri_centroid(t):
    p = [ue(v) for v in t[0]]
    return tuple(sum(q[a] for q in p) / 3 for a in range(3))

# ---- 朝向 ----
fwd = args.forward
if fwd == 'auto':
    fm = set(args.front_mats.split(','))
    pts = [tri_centroid(t) for t in tris if order[t[2]] in fm]
    if not pts:
        sys.exit('找不到前脸材质 %s，用 --forward 指定' % args.front_mats)
    mx, my = (bb[0] + bb[1]) / 2, (bb[2] + bb[3]) / 2
    ax = sum(p[0] for p in pts) / len(pts) - mx
    ay = sum(p[1] for p in pts) / len(pts) - my
    print('front materials centroid offset from center: dx=%.1f dy=%.1f' % (ax, ay))
    fwd = ('+X' if ax > 0 else '-X') if abs(ax) >= abs(ay) else ('+Y' if ay > 0 else '-Y')
print('forward ->', fwd)
ROT = {'+X': lambda x, y: (x, y), '-X': lambda x, y: (-x, -y), '+Y': lambda x, y: (y, -x), '-Y': lambda x, y: (-y, x)}[fwd]

if args.no_recenter:
    rx = ry = 0.0; zbase = 0.0
    cx0 = cy0 = 0.0
else:
    rxy = [ROT(x, y) for x, y in zip(xs, ys)]
    cx0 = (min(p[0] for p in rxy) + max(p[0] for p in rxy)) / 2
    cy0 = (min(p[1] for p in rxy) + max(p[1] for p in rxy)) / 2
    zbase = bb[4]

def T(p):
    x, y = ROT(p[0], p[1])
    return (x - cx0, y - cy0, p[2] - zbase)

def Tn(n):
    x, y = ROT(n[0], -n[1])  # 法线同样先FBX->UE(翻y)再旋转
    return (x, y, n[2])

P = [T(ue(i)) for i in range(len(V) // 3)]
tx = [P[i][0] for i in used_verts]; ty = [P[i][1] for i in used_verts]; tz = [P[i][2] for i in used_verts]
print('after: x[%.1f,%.1f] y[%.1f,%.1f] z[%.1f,%.1f]' % (min(tx), max(tx), min(ty), max(ty), min(tz), max(tz)))

def tcent(t):
    p = [P[v] for v in t[0]]
    return tuple(sum(q[a] for q in p) / 3 for a in range(3))

# ---- 车轮连通块 ----
def bbox_of(tlist):
    vs = set()
    for ti in tlist: vs.update(tris[ti][0])
    a = [P[v] for v in vs]
    return [min(p[k] for p in a) for k in range(3)] + [max(p[k] for p in a) for k in range(3)]

def update_info(c):
    b = bbox_of(c['tris'])
    c['bb'], c['dia'] = b, b[5] - b[2]
    c['ctr'] = ((b[0] + b[3]) / 2, (b[1] + b[4]) / 2, (b[2] + b[5]) / 2)
    c['mats'] = collections.Counter(order[tris[ti][2]] for ti in c['tris'])
    return c

def print_info(info):
    print('wheel/tire components:', len(info))
    for c in info[:14]:
        print('  %5d tris dia=%.1f ctr=(%.1f,%.1f,%.1f) y[%.1f,%.1f] z[%.1f,%.1f] %s' % (
            len(c['tris']), c['dia'], c['ctr'][0], c['ctr'][1], c['ctr'][2], c['bb'][1], c['bb'][4], c['bb'][2], c['bb'][5], dict(c['mats'])))

def skin_wheel_tris(names):
    """骨骼网格FBX：按蒙皮认轮子。每个控制点取权重最大的骨骼，面按三个顶点投票；骨骼是轮子骨骼或其子骨骼就归这个轮子。"""
    models = {m.props[0]: m.props[1].split('\x00')[0] for m in obj.find('Model')}
    clusters = {d.props[0]: d for d in obj.find('Deformer') if d.props[2] == 'Cluster'}
    parent_of, cluster_bone = {}, {}
    for c in root.first('Connections').children:
        if c.props[0] != 'OO': continue
        a, b = c.props[1], c.props[2]
        if a in models and b in models: parent_of[a] = b
        elif a in models and b in clusters: cluster_bone[b] = a
    missing = [n for n in names if n not in models.values()]
    if missing: sys.exit('FBX里没有这些骨骼: %s' % missing)
    best = {}
    for cid, cl in clusters.items():
        idx, wts = cl.first('Indexes'), cl.first('Weights')
        if idx is None or wts is None: continue
        bone = cluster_bone.get(cid)
        for i, w in zip(idx.props[0], wts.props[0]):
            if w > best.get(i, (0.0, None))[0]: best[i] = (w, bone)
    cache = {}
    def wheel_of(bone):
        if bone not in cache:
            b, r = bone, -1
            while b is not None:
                if models.get(b) in names: r = names.index(models[b]); break
                b = parent_of.get(b)
            cache[bone] = r
        return cache[bone]
    lists = [[] for _ in names]
    for ti, t in enumerate(tris):
        votes = collections.Counter(wheel_of(best.get(v, (0.0, None))[1]) for v in t[0])
        w = votes.most_common(1)[0][0]
        if w >= 0: lists[w].append(ti)
    for n, tl in zip(names, lists):
        if not tl: sys.exit('骨骼 %s 上没有蒙皮的面' % n)
    return lists

zmin = min(tz)
if args.wheel_bones:
    names = [n for n in args.wheel_bones.split(',') if n]
    if len(names) != 4: sys.exit('--wheel-bones 要给4个骨骼名')
    info = [update_info({'tris': tl}) for tl in skin_wheel_tris(names)]
    print_info(info)
    ground, spare = list(info), []
    maxdia = max(c['dia'] for c in ground)
else:
    def key(i):
        return (round(V[3 * i], 2), round(V[3 * i + 1], 2), round(V[3 * i + 2], 2))
    parent = {}
    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]; a = parent[a]
        return a
    wheel_tris = [ti for ti, t in enumerate(tris) if order[t[2]] in (args.hub_mat, args.tire_mat)]
    for ti in wheel_tris:
        ks = [key(v) for v in tris[ti][0]]
        for k in ks[1:]:
            ra, rb = find(ks[0]), find(k)
            if ra != rb: parent[ra] = rb
    comps = collections.defaultdict(list)
    for ti in wheel_tris:
        comps[find(key(tris[ti][0][0]))].append(ti)
    info = [update_info({'tris': tl}) for tl in comps.values()]
    info.sort(key=lambda c: -len(c['tris']))
    print_info(info)

    # 真轮胎候选：含Tire材质、直径接近最大值
    tire_c = [c for c in info if c['mats'].get(args.tire_mat, 0) > 0]
    maxdia = max(c['dia'] for c in tire_c)
    tire_c = [c for c in tire_c if c['dia'] > 0.7 * maxdia]
    ground = [c for c in tire_c if c['bb'][2] - zmin < 0.15 * maxdia]
    spare = [c for c in tire_c if c not in ground]
print('tires: %d on ground, %d off ground (spare)' % (len(ground), len(spare)))
for c in spare:
    print('  spare ctr=(%.1f,%.1f,%.1f) zmin=%.1f' % (c['ctr'] + (c['bb'][2],)))

# ---- 前轮回正：模型里前轮是打方向的状态时，把落在前轮里的面绕轮心竖直轴转回去 ----
rot_of_tri = {}   # 三角形 -> 绕z转的角度(弧度)，写法线时用
comp_of_tri = None

def vertex_components():
    """按共用顶点序号把三角形分成连通块，返回每个三角形的块号。"""
    up = list(range(len(V) // 3))
    def f(a):
        while up[a] != a:
            up[a] = up[up[a]]; a = up[a]
        return a
    for t in tris:
        r0 = f(t[0][0])
        for v in t[0][1:]:
            r = f(v)
            if r != r0: up[r] = r0
    return [f(t[0][0]) for t in tris]

if args.straighten_front:
    mean_x = sum(c['ctr'][0] for c in ground) / len(ground)
    for c in [c for c in ground if c['ctr'][0] > mean_x]:
        cx, cy, cz = c['ctr']
        r = c['dia'] / 2
        vs = set(v for ti in c['tris'] for v in tris[ti][0])
        best = None
        for k in range(-180, 181):   # -45..45度，步长0.25度：轮胎沿车轴方向的投影宽度最小的方向就是车轴
            a = math.radians(k * 0.25)
            ax, ay = -math.sin(a), math.cos(a)
            d = [(P[v][0] - cx) * ax + (P[v][1] - cy) * ay for v in vs]
            if best is None or max(d) - min(d) < best[0]:
                best = (max(d) - min(d), a)
        width, a = best
        ax, ay, fx, fy = -math.sin(a), math.cos(a), math.cos(a), math.sin(a)
        sel = []
        for ti, t in enumerate(tris):
            px, py, pz = tcent(t)
            lx, ly = (px - cx) * fx + (py - cy) * fy, (px - cx) * ax + (py - cy) * ay
            if abs(ly) <= width / 2 + 2 and math.hypot(lx, pz - cz) < r:
                sel.append(ti)
        # 按顶点连通块整块取舍(块里一半以上的面在轮子里就整块转，否则整块不转)，免得一个零件被转一半、面被拉长
        if comp_of_tri is None:
            comp_of_tri = vertex_components()
        comp_size = collections.Counter(comp_of_tri)
        comp_sel = collections.Counter(comp_of_tri[ti] for ti in sel)
        keep = set(k for k, n in comp_sel.items() if n * 2 >= comp_size[k])
        sel = [ti for ti in range(len(tris)) if comp_of_tri[ti] in keep]
        sel_set = set(sel)
        sel_verts = set(v for ti in sel for v in tris[ti][0])
        shared = set(v for ti, t in enumerate(tris) if ti not in sel_set for v in t[0]) & sel_verts
        print('straighten front wheel ctr=(%.1f,%.1f,%.1f): yaw %.2f deg, tire width %.1f, %d tris rotated %s, %d verts shared with unrotated tris' % (
            cx, cy, cz, math.degrees(a), width, len(sel), dict(collections.Counter(order[tris[ti][2]] for ti in sel)), len(shared)))
        ca, sa = math.cos(-a), math.sin(-a)
        for v in sel_verts:
            x, y, z = P[v]
            P[v] = (cx + (x - cx) * ca - (y - cy) * sa, cy + (x - cx) * sa + (y - cy) * ca, z)
        for ti in sel: rot_of_tri[ti] = -a
    for c in info: update_info(c)
    print('after straighten:')
    print_info(info)

# 触地轮胎 -> 前/后 x 左/右
xs_g = sorted(set(round(c['ctr'][0], 0) for c in ground))
clusters = []
for x in xs_g:
    if clusters and x - clusters[-1][-1] < 0.5 * maxdia: clusters[-1].append(x)
    else: clusters.append([x])
print('axle x clusters:', clusters)
if len(clusters) != 2:
    sys.exit('预期前后2根轴，实际%d，需要人工看一下' % len(clusters))
front_x = sum(clusters[1]) / len(clusters[1])
def axle_of(c): return 'F' if abs(c['ctr'][0] - front_x) < 0.5 * maxdia else 'B'
def side_of(c): return 'L' if c['ctr'][1] < 0 else 'R'   # UE里车头+X时，左=-Y
groups = collections.defaultdict(list)
for c in ground:
    groups[axle_of(c) + side_of(c)].append(c)
BONE_NAMES = ['Phys_Wheel_FL', 'Phys_Wheel_FR', 'Phys_Wheel_BL', 'Phys_Wheel_BR']
wheel_bone = {}
bone_pos = []
for bi, bn in enumerate(BONE_NAMES):
    g = groups.get(bn[-2:], [])
    if not g: sys.exit('缺少轮位 ' + bn)
    px = sum(c['ctr'][0] for c in g) / len(g)
    py = sum(c['ctr'][1] for c in g) / len(g)
    pz = sum(c['ctr'][2] for c in g) / len(g)
    bone_pos.append((bn, (px, py, pz), max(c['dia'] for c in g) / 2, len(g)))
    for c in g: wheel_bone[id(c)] = bi + 1
print('bones:')
for bn, p, r, n in bone_pos:
    print('  %s ue=(%.1f, %.1f, %.1f) radius=%.1f tires=%d' % (bn, p[0], p[1], p[2], r, n))

# 其余wheel/hub小块：归最近的触地轮胎(含备胎当候选，备胎的归root)
cands = [(c, wheel_bone[id(c)]) for c in ground] + [(c, 0) for c in spare]
bone_of_tri = {}
for c in info:
    if id(c) in wheel_bone:
        for ti in c['tris']: bone_of_tri[ti] = wheel_bone[id(c)]
        continue
    if c in spare:
        for ti in c['tris']: bone_of_tri[ti] = 0
        continue
    best = min(cands, key=lambda cb: (cb[0]['ctr'][0] - c['ctr'][0]) ** 2 + (cb[0]['ctr'][2] - c['ctr'][2]) ** 2 + (cb[0]['ctr'][1] - c['ctr'][1]) ** 2)
    d = math.sqrt((best[0]['ctr'][0] - c['ctr'][0]) ** 2 + (best[0]['ctr'][2] - c['ctr'][2]) ** 2 + (best[0]['ctr'][1] - c['ctr'][1]) ** 2)
    b = best[1] if d < 0.8 * maxdia else 0
    for ti in c['tris']: bone_of_tri[ti] = b

# 其它材质落在触地轮圆柱里的面(制动鼓/轴头)也跟着转
extra = collections.Counter()
dropped = set()
drop_mats = set(m for m in args.drop_in_wheel.split(',') if m)
for ti, t in enumerate(tris):
    if ti in bone_of_tri: continue
    cx, cy, cz = tcent(t)
    for c, bi in cands:
        if bi == 0: continue
        r = c['dia'] / 2
        if math.hypot(cx - c['ctr'][0], cz - c['ctr'][2]) < 0.92 * r and c['bb'][1] - 2 <= cy <= c['bb'][4] + 2:
            if order[t[2]] in drop_mats:
                dropped.add(ti)   # 落在轮子圆柱里的这种材质的面(比如轮拱内衬片)直接删掉
            else:
                bone_of_tri[ti] = bi
                extra[order[t[2]]] += 1
            break
if args.whole_parts:
    # 按顶点连通块整块取舍：块里一半以上的面挂到了某个轮子就整块挂过去，否则整块留在root(免得弹簧/轮拱这类零件下半截跟着轮子转)
    if comp_of_tri is None:
        comp_of_tri = vertex_components()
    comp_tris = collections.defaultdict(list)
    for ti in range(len(tris)):
        if ti not in dropped: comp_tris[comp_of_tri[ti]].append(ti)
    moved = collections.Counter()
    for tl in comp_tris.values():
        bones = collections.Counter(bone_of_tri.get(ti, 0) for ti in tl)
        b, n = bones.most_common(1)[0]
        if n * 2 < len(tl): b = 0
        for ti in tl:
            if bone_of_tri.get(ti, 0) != b:
                moved['%s->%d' % (order[tris[ti][2]], b)] += 1
                bone_of_tri[ti] = b
    print('--whole-parts reassigned tris:', dict(moved))
print('dropped tris:', len(dropped))
print('extra tris attached to wheels by material:', dict(extra))
print('tris per bone:', dict(collections.Counter(bone_of_tri.get(ti, 0) for ti in range(len(tris)))))
spare_tris = sum(len(c['tris']) for c in spare)
print('spare tris left on root:', spare_tris)

# ---- 抬高底盘：轮子和轮骨不动(轮底仍在z=0)，root上的面整体上移 ----
body_lift = args.body_lift * sum(2 * r for _, _, r, _ in bone_pos) / len(bone_pos)
if body_lift:
    print('body lift: %.1f (%.3f x mean wheel diameter), body height %.1f -> %.1f; physics box center z += %.1f' % (
        body_lift, args.body_lift, max(tz), max(tz) + body_lift, body_lift))

# ---- glTF ----
blob = bytearray()
buffer_views, accessors, primitives, gl_materials = [], [], [], []
def add_view(data, target=None):
    while len(blob) % 4: blob.append(0)
    off = len(blob); blob.extend(data)
    view = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
    if target: view["target"] = target
    buffer_views.append(view); return len(buffer_views) - 1
def add_acc(view, comp, count, typ, mn=None, mx=None):
    acc = {"bufferView": view, "componentType": comp, "count": count, "type": typ}
    if mn is not None: acc["min"], acc["max"] = mn, mx
    accessors.append(acc); return len(accessors) - 1

per_mat = collections.defaultdict(list)
for ti, t in enumerate(tris):
    if ti in dropped: continue
    per_mat[t[2]].append(ti)
for m in sorted(per_mat):
    tl = per_mat[m]
    pos, nor, jts, wts = array('f'), array('f'), bytearray(), array('f')
    uvs = [array('f') for _ in uv_layers]
    for ti in tl:
        bone = bone_of_tri.get(ti, 0)
        vs, cs, _ = tris[ti]
        for k in range(3):
            x, y, z = P[vs[k]]
            if bone == 0: z += body_lift
            pos.extend((x / 100.0, z / 100.0, y / 100.0))     # glTF=(ue.x, ue.z, ue.y)/100，和公交那次校准一致
            c = cs[k]
            nc = vs[k] if normals_by_vertex else c
            nx, ny, nz = Tn((normals[3 * nc], normals[3 * nc + 1], normals[3 * nc + 2]))
            if ti in rot_of_tri:   # 前轮回正转过的面，法线跟着转
                ra = rot_of_tri[ti]
                nx, ny = nx * math.cos(ra) - ny * math.sin(ra), nx * math.sin(ra) + ny * math.cos(ra)
            nor.extend((nx, nz, ny))
            jts.extend((bone, 0, 0, 0))
            wts.extend((1.0, 0.0, 0.0, 0.0))
            for li, (uv, uvi, by_vertex) in enumerate(uv_layers):
                idx = vs[k] if by_vertex else c
                if uvi is not None: idx = uvi[idx]
                uvs[li].extend((uv[2 * idx], 1.0 - uv[2 * idx + 1]))
    n = len(tl) * 3
    px_, py_, pz_ = pos[0::3], pos[1::3], pos[2::3]
    attrs = {}
    attrs["POSITION"] = add_acc(add_view(pos.tobytes(), 34962), 5126, n, "VEC3", [min(px_), min(py_), min(pz_)], [max(px_), max(py_), max(pz_)])
    attrs["NORMAL"] = add_acc(add_view(nor.tobytes(), 34962), 5126, n, "VEC3")
    for li in range(len(uv_layers)):
        attrs["TEXCOORD_%d" % li] = add_acc(add_view(uvs[li].tobytes(), 34962), 5126, n, "VEC2")
    attrs["JOINTS_0"] = add_acc(add_view(bytes(jts), 34962), 5121, n, "VEC4")
    attrs["WEIGHTS_0"] = add_acc(add_view(wts.tobytes(), 34962), 5126, n, "VEC4")
    ind = array('I', range(n))
    a_idx = add_acc(add_view(ind.tobytes(), 34963), 5125, n, "SCALAR")
    gl_materials.append({"name": order[m], "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.0, "roughnessFactor": 0.8}, "doubleSided": False})
    primitives.append({"attributes": attrs, "indices": a_idx, "material": len(gl_materials) - 1})

BONES = [('root', (0.0, 0.0, 0.0))] + [(bn, p) for bn, p, _, _ in bone_pos]
def to_gltf(u): return [u[0] / 100.0, u[2] / 100.0, u[1] / 100.0]
nodes = []
for name, u in BONES:
    nodes.append({"name": name, "translation": to_gltf(u)})
nodes[0]["children"] = [1, 2, 3, 4]
for n in nodes[1:]:
    n["translation"] = [a - b for a, b in zip(n["translation"], nodes[0]["translation"])]
nodes.append({"name": args.mesh, "mesh": 0, "skin": 0})
ibm = bytearray()
for name, u in BONES:
    t = to_gltf(u)
    ibm += struct.pack("<16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -t[0], -t[1], -t[2], 1)
a_ibm = add_acc(add_view(bytes(ibm)), 5126, len(BONES), "MAT4")

gltf = {
    "asset": {"version": "2.0", "generator": "vehicle skin script"},
    "scene": 0,
    "scenes": [{"nodes": [0, len(nodes) - 1]}],
    "nodes": nodes,
    "skins": [{"joints": list(range(len(BONES))), "inverseBindMatrices": a_ibm, "skeleton": 0}],
    "meshes": [{"name": args.mesh, "primitives": primitives}],
    "materials": gl_materials,
    "accessors": accessors,
    "bufferViews": buffer_views,
    "buffers": [{"byteLength": len(blob)}],
}
js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
while len(js) % 4: js += b" "
while len(blob) % 4: blob.append(0)
total = 12 + 8 + len(js) + 8 + len(blob)
with open(args.out, "wb") as f:
    f.write(struct.pack("<4sII", b"glTF", 2, total))
    f.write(struct.pack("<I4s", len(js), b"JSON")); f.write(js)
    f.write(struct.pack("<I4s", len(blob), b"BIN\0")); f.write(blob)
print("wrote", args.out, total, "bytes,", len(primitives), "primitives")
