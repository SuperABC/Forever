# 坦克(T-34-85)带骨骼模型生成(2026-12-10)：按match_tank_parts.py得到的零件实例，用零件网格重新拼出整车，写成带蒙皮的GLB。
#   python -X utf8 make_tank_glb.py            先跑 export_tank_parts.py、match_tank_parts.py
# 输出 Saved/TankRig/SK_T34.glb、rig.json(骨骼位置/轮子半径/车身包围盒，给蓝图脚本和mod用)、preview_*.png(目检)。
# 和原整车网格的差别：
#   - 去掉天线(SM_T34_Ex_10)；炮塔顶开着的舱盖(SM_T34_Hatch_2)绕铰链转到盖上；主炮(零件自带约13度仰角)绕耳轴放平。
#   - 零件对不上的零碎三角形(螺栓/铭牌，约1.4%)从整车网格原样带过来。
# 骨骼(全部在UE坐标下定义：x前、y右、z上，厘米；左=-y)：
#   root
#   ├ turret(炮塔座圈中心，绕z转) ─ gun(耳轴，绕y俯仰) ─ muzzle(炮口)
#   ├ exhaust_l / exhaust_r(车尾两根排气管口)
#   ├ wheel_l_0..6 / wheel_r_0..6(从前到后：诱导轮、5个负重轮、主动轮；轴是骨骼局部y)
#   └ track_l_00..71 / track_r_00..71(每块履带板一根，序号沿"前进时履带板运动的方向"递增：上面一段向前、绕过前轮向下、底下向后)
# 履带板有两种板型交替，同型的板隔一块才重复，所以履带动画是"每块板向后数第2块的位置插值"(UE侧SetBoneChainPhase的stride=2)。
# 履带板骨骼带旋转：同型的板在各自骨骼局部坐标里形状完全相同，插值骨骼变换就等于把板搬到下一个位置。
# GLB坐标约定同Tools/Internal/VehicleRig/make_vehicle_glb.py：glTF=(ue.x, ue.z, ue.y)/100。
import collections
import json
import math
import os
import struct

import numpy as np

import tank_geom as tg

OUT = os.path.join(tg.RIG_DIR, 'SK_T34.glb')
SKIP_PARTS = {'SM_T34_Ex_10'}                       # 天线
TURRET_PARTS = {'SM_T34_Turret', 'SM_T34_Turret_In', 'SM_T34_Turret_In_Detail', 'SM_T34_Hatch_1', 'SM_T34_Hatch_2'}
GUN_PARTS = {'SM_T34_MainGun'}
OPEN_HATCH = 'SM_T34_Hatch_2'                       # 开着的舱盖
ROOF_HATCH = 'SM_T34_Hatch_1'                       # 同一块炮塔顶板上关着的舱盖，取它的法线当顶板法线
WHEEL_PARTS = {'SM_T34_Wheel_1_L': 26.6, 'SM_T34_Wheel_2_L': 43.9, 'SM_T34_Wheel_3_L': 34.7}   # 零件 -> 半径
TRACK_PART = 'SM_T34_Track_L'
EXHAUST_PARTS = ('SM_T34_EX_3', 'SM_T34_EX_9')
GUN_PIVOT_X = 85.0                                  # 耳轴的x(炮盾中间)，z取炮管轴线在这里的高度
TURRET_INTERIOR_MATERIAL = 'M_T34_Turret_Detail_In'


def slot_materials():
    """零件名 -> [材质槽下标对应的材质资产名]。FBX里的材质名是槽名，和实际材质不一定同名，以parts.json记的为准。"""
    parts = json.load(open(os.path.join(tg.RIG_DIR, 'parts.json'), encoding='utf-8'))
    table = {}
    for info in parts['meshes']:
        table[info['name']] = dict(s.split('=') for s in info['slots'])   # 槽名 -> 材质名
    return table


class Soup:
    """三角形汤：每个三角形3个顶点各自带位置/法线/UV，外加材质名和骨骼号。"""

    def __init__(self):
        self.pos, self.nor, self.uv, self.mat, self.bone = [], [], [], [], []

    def add(self, pos, nor, uv, mat_names, bone):
        n = len(pos)
        self.pos.append(pos); self.nor.append(nor); self.uv.append(uv)
        self.mat.extend(mat_names); self.bone.append(np.broadcast_to(np.asarray(bone, dtype=np.int64), (n,)).copy())

    def finish(self):
        self.pos = np.concatenate(self.pos); self.nor = np.concatenate(self.nor); self.uv = np.concatenate(self.uv)
        self.bone = np.concatenate(self.bone); self.mat = np.array(self.mat)


def part_soup(mesh, R, t, mirror):
    pos = mesh.P[mesh.tris] @ R.T + t                       # (Nt,3,3)
    nor = mesh.normals[mesh.corners] @ R.T
    uv_data, uv_index = mesh.uvs[0]
    uv = uv_data[uv_index[mesh.corners]]
    if mirror:                                             # 镜像实例：翻转绕序
        pos, nor, uv = pos[:, ::-1], nor[:, ::-1], uv[:, ::-1]
    return pos, nor, uv


def sample_surface(tri_pos, spacing):
    """在一批三角形(M,3,3)的表面上按不大于spacing的间距撒点(重心坐标网格)，返回(N,3)。"""
    out = []
    edge = np.maximum.reduce([np.linalg.norm(tri_pos[:, 1] - tri_pos[:, 0], axis=1), np.linalg.norm(tri_pos[:, 2] - tri_pos[:, 1], axis=1),
                              np.linalg.norm(tri_pos[:, 0] - tri_pos[:, 2], axis=1)])
    steps = np.clip(np.ceil(edge / spacing).astype(int), 1, 60)
    for n in np.unique(steps):
        T = tri_pos[steps == n]
        i, j = np.meshgrid(np.arange(n + 1), np.arange(n + 1), indexing='ij')
        ok = i + j <= n
        u, v = i[ok] / n, j[ok] / n
        w = 1.0 - u - v
        out.append((T[:, None, 0, :] * w[None, :, None] + T[:, None, 1, :] * u[None, :, None] + T[:, None, 2, :] * v[None, :, None]).reshape(-1, 3))
    return np.concatenate(out)


def rot_y(theta):
    c, s = math.cos(theta), math.sin(theta)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def fit_link(ref_c, tgt_c, R0, t0):
    """求把参考履带板搬到目标履带板的刚体变换(得分, R, t)。履带在拐弯处的板被略微压弯过，不是严格的刚体复制，
    各板的顶点顺序也不一样，所以用ICP：从(R0, t0)(按履带走向估的初值)出发，反复"三角形重心找最近点 -> Kabsch"。
    得分=参考板重心搬过去后离目标板重心不到0.5cm的比例。"""
    R, t = R0, t0
    for _ in range(15):
        dist = np.linalg.norm((ref_c @ R.T + t)[:, None, :] - tgt_c[None, :, :], axis=2)
        near, d = dist.argmin(axis=1), dist.min(axis=1)
        ok = d < max(2.0, np.percentile(d, 80))
        R, t, _ = tg.kabsch(ref_c[ok], tgt_c[near[ok]])
    d = np.linalg.norm((ref_c @ R.T + t)[:, None, :] - tgt_c[None, :, :], axis=2).min(axis=1)
    return float((d < 0.5).mean()), R, t


def main():
    instances = json.load(open(os.path.join(tg.RIG_DIR, 'assembly.json'), encoding='utf-8'))
    claim = np.load(os.path.join(tg.RIG_DIR, 'assembly_claims.npy'))
    mats = slot_materials()
    meshes = {}

    def mesh_of(name):
        if name not in meshes: meshes[name] = tg.load(name)
        return meshes[name]

    def inst_of(name):
        return [a for a in instances if a['part'] == name]

    # ---- 骨骼表：名字 -> (全局旋转R, 全局位置c, 父骨骼名) ----
    bones = collections.OrderedDict()
    bones['root'] = (np.eye(3), np.zeros(3), None)

    # 炮塔座圈中心：炮塔壳最低一圈顶点的包围盒中心。
    turret = inst_of('SM_T34_Turret')[0]
    tp = mesh_of('SM_T34_Turret').P @ np.array(turret['R']).T + np.array(turret['t'])
    rim = tp[tp[:, 2] < tp[:, 2].min() + 3]
    turret_pivot = np.array([(rim[:, 0].min() + rim[:, 0].max()) / 2, (rim[:, 1].min() + rim[:, 1].max()) / 2, rim[:, 2].min()])
    bones['turret'] = (np.eye(3), turret_pivot, 'root')

    # 主炮：炮管(x>150的顶点)主方向=轴线，绕耳轴放平。
    gun = inst_of('SM_T34_MainGun')[0]
    gR, gt = np.array(gun['R']), np.array(gun['t'])
    gp = mesh_of('SM_T34_MainGun').P @ gR.T + gt
    barrel = gp[gp[:, 0] > 150]
    bc = barrel.mean(axis=0)
    axis = np.linalg.svd(barrel - bc)[2][0]
    if axis[0] < 0: axis = -axis
    elevation = math.atan2(axis[2], axis[0])
    pivot = bc + axis * ((GUN_PIVOT_X - bc[0]) / axis[0])
    level = rot_y(elevation)                               # 把仰着的轴线转到水平
    gun_R, gun_t = level @ gR, (gt - pivot) @ level.T + pivot
    gp2 = mesh_of('SM_T34_MainGun').P @ gun_R.T + gun_t
    tip = gp2[gp2[:, 0] > gp2[:, 0].max() - 20]
    muzzle = np.array([gp2[:, 0].max(), (tip[:, 1].min() + tip[:, 1].max()) / 2, (tip[:, 2].min() + tip[:, 2].max()) / 2])
    bones['gun'] = (np.eye(3), pivot, 'turret')
    bones['muzzle'] = (np.eye(3), muzzle, 'gun')
    print('turret pivot %s | gun elevation in part %.1f deg, trunnion %s, muzzle %s' % (
        turret_pivot.round(1), math.degrees(elevation), pivot.round(1), muzzle.round(1)))

    # 排气口：车尾两个排气管罩的最后端。
    exhausts = []
    for name in EXHAUST_PARTS:
        a = inst_of(name)[0]
        p = mesh_of(name).P @ np.array(a['R']).T + np.array(a['t'])
        exhausts.append(np.array([p[:, 0].min(), (p[:, 1].min() + p[:, 1].max()) / 2, (p[:, 2].min() + p[:, 2].max()) / 2]))
    exhausts.sort(key=lambda e: e[1])
    bones['exhaust_l'] = (np.eye(3), exhausts[0], 'root')
    bones['exhaust_r'] = (np.eye(3), exhausts[1], 'root')

    # 轮子：每侧按x从前到后编号。
    wheels = [(a, WHEEL_PARTS[a['part']]) for a in instances if a['part'] in WHEEL_PARTS]
    wheel_bone = {}
    rig_wheels = []
    for side, sign in (('l', -1), ('r', 1)):
        group = sorted([w for w in wheels if np.sign(w[0]['t'][1]) == sign], key=lambda w: -w[0]['t'][0])
        for i, (a, radius) in enumerate(group):
            name = 'wheel_%s_%d' % (side, i)
            bones[name] = (np.eye(3), np.array(a['t']), 'root')
            wheel_bone[id(a)] = name
            rig_wheels.append({'bone': name, 'position': [round(v, 2) for v in a['t']], 'radius': radius})

    # 履带：零件的72个连通块=72块板，按侧视的极角顺时针排(=前进时板的运动方向)，同型的板对参考板求刚体变换当骨骼朝向。
    track_mesh = mesh_of(TRACK_PART)
    lab, link_count = tg.components(track_mesh)
    tc_all = track_mesh.centroids()
    a_, b_, c_ = track_mesh.P[track_mesh.tris[:, 0]], track_mesh.P[track_mesh.tris[:, 1]], track_mesh.P[track_mesh.tris[:, 2]]
    edges_all = np.sort(np.stack([np.linalg.norm(b_ - c_, axis=1), np.linalg.norm(c_ - a_, axis=1), np.linalg.norm(a_ - b_, axis=1)], axis=1), axis=1)
    links = []
    for k in range(link_count):
        ti = np.nonzero(lab == k)[0]
        P = track_mesh.P[np.unique(track_mesh.tris[ti])]
        links.append({'tris': ti, 'center': (P.min(axis=0) + P.max(axis=0)) / 2, 'count': len(ti)})
    # 沿履带一块接一块地排：从上面一段正中的那块出发，先往前(+x)走，之后每次取最近的还没排的板。
    # (按极角排不行：两种板型的中心离履带中线的距离不同，拐弯处角度会交错。)
    loop_center = np.mean([l['center'] for l in links], axis=0)
    top = [l for l in links if l['center'][2] > loop_center[2]]
    start = min(top, key=lambda l: abs(l['center'][0] - loop_center[0]))
    ordered, rest = [start], [l for l in links if l is not start]
    ahead = [l for l in rest if l['center'][0] > start['center'][0] and l['center'][2] > loop_center[2]]
    nxt = min(ahead, key=lambda l: np.linalg.norm(l['center'] - start['center']))
    while True:
        ordered.append(nxt)
        rest = [l for l in rest if l is not nxt]            # 不能用list.remove：字典里有numpy数组，==比较会报错
        if not rest: break
        nxt = min(rest, key=lambda l: np.linalg.norm(l['center'] - ordered[-1]['center']))
    links = ordered
    gaps = [np.linalg.norm(links[i]['center'] - links[(i + 1) % len(links)]['center']) for i in range(len(links))]
    print('track link spacing: min %.1f max %.1f (cm)' % (min(gaps), max(gaps)))
    kinds = [l['count'] for l in links]
    assert all(kinds[i] == kinds[i % 2] for i in range(len(kinds))), 'track links do not alternate: %s' % kinds
    # 每块板的走向：前后两块板(顶点平均位置)的连线方向，在xz平面里；初值旋转=绕y轴把x转到这个方向。
    n_links = len(links)
    for l in links:
        l['mean'] = track_mesh.P[np.unique(track_mesh.tris[l['tris']])].mean(axis=0)
    for i, l in enumerate(links):
        d = links[(i + 1) % n_links]['mean'] - links[i - 1]['mean']
        ang = math.atan2(d[2], d[0])
        c, s_ = math.cos(ang), math.sin(ang)
        l['tangent_R'] = np.array([[c, 0, -s_], [0, 1, 0], [s_, 0, c]])    # x -> (cos, 0, sin)
    worst, scores = 1.0, []
    for kind_start in (0, 1):
        ref = links[kind_start]
        ref_c = tc_all[ref['tris']]
        ref['R'], ref['t'] = np.eye(3), np.zeros(3)
        for l in links[kind_start + 2::2]:
            R0 = l['tangent_R'] @ ref['tangent_R'].T
            score, R, t = fit_link(ref_c, tc_all[l['tris']], R0, l['mean'] - ref['mean'] @ R0.T)
            scores.append(score); worst = min(worst, score)
            l['R'], l['t'] = R, t
        for l in links[kind_start::2]:
            l['origin'] = ref['mean'] @ l['R'].T + l['t']     # 骨骼原点=参考板的顶点平均位置搬过去
    print('track link fit (share of triangle centroids within 0.5cm): min %.2f median %.2f' % (min(scores), float(np.median(scores))))
    print('track: %d links per side, kinds %s, worst link fit %.3f' % (link_count, kinds[:2], worst))
    track_bone = {}
    for a in inst_of(TRACK_PART):
        side = 'l' if a['t'][1] < 0 else 'r'
        R0, t0 = np.array(a['R']), np.array(a['t'])
        for i, l in enumerate(links):
            name = 'track_%s_%02d' % (side, i)
            bones[name] = (R0 @ l['R'], l['origin'] @ R0.T + t0, 'root')
            track_bone[(id(a), i)] = name
    bone_index = {name: i for i, name in enumerate(bones)}
    assert len(bones) < 256

    # ---- 拼装 ----
    soup = Soup()
    # 开着的舱盖：保持铰链(局部y轴、过零件原点)不动，把板面法线(局部z)转到炮塔顶板法线。
    roof_n = np.array(inst_of(ROOF_HATCH)[0]['R'])[:, 2]
    for a in instances:
        name = a['part']
        if name in SKIP_PARTS: continue
        mesh = mesh_of(name)
        R, t = np.array(a['R']), np.array(a['t'])
        bone = 'root'
        if name in GUN_PARTS:
            R, t, bone = gun_R, gun_t, 'gun'
        elif name in TURRET_PARTS:
            bone = 'turret'
            if name == OPEN_HATCH:
                y = R[:, 1]
                z = roof_n - y * np.dot(roof_n, y); z /= np.linalg.norm(z)
                x = np.cross(y, z)
                closed = np.stack([x, y, z], axis=1)
                print('hatch %s: was normal %s, closed normal %s, rotated %.1f deg about hinge' % (
                    name, R[:, 2].round(2), z.round(2), math.degrees(math.acos(np.clip(np.dot(R[:, 2], z), -1, 1)))))
                R = closed
        elif name in WHEEL_PARTS:
            bone = wheel_bone[id(a)]
        slot_to_mat = mats[name]
        # FBX里的材质名一般就是材质资产名；个别是槽名时按parts.json换成材质名。
        tri_mats = [slot_to_mat.get(mesh.mats[m], mesh.mats[m]) for m in mesh.mat]
        pos, nor, uv = part_soup(mesh, R, t, a['mirror'])
        if name == TRACK_PART:
            tri_bone = np.zeros(len(mesh.tris), dtype=np.int64)
            for i, l in enumerate(links):
                tri_bone[l['tris']] = bone_index[track_bone[(id(a), i)]]
            soup.add(pos, nor, uv, tri_mats, tri_bone)
        else:
            soup.add(pos, nor, uv, tri_mats, bone_index[bone])

    # 零件对不上的零碎三角形：从整车网格带过来。天线/开着的舱盖/轮子范围里的不要(轮子已经用完整零件替换)。
    whole = tg.load('SM_T-34-85')
    wc = whole.centroids()
    left = claim < 0
    drop = np.zeros(len(wc), dtype=bool)
    for a in instances:
        if a['part'] in SKIP_PARTS or a['part'] == OPEN_HATCH:
            p = mesh_of(a['part']).P @ np.array(a['R']).T + np.array(a['t'])
            drop |= np.all((wc > p.min(axis=0) - 3) & (wc < p.max(axis=0) + 3), axis=1)
        if a['part'] in WHEEL_PARTS:
            r, c = WHEEL_PARTS[a['part']] + 2.5, np.array(a['t'])
            drop |= (np.hypot(wc[:, 0] - c[0], wc[:, 2] - c[2]) < r) & (np.abs(wc[:, 1] - c[1]) < 30)
    # 保险：没完全对上的零件实例(claimed < part_tris)，它包围盒里剩下的原三角形如果贴在这个实例的表面上，就是同一块几何的重复
    # (配准的转角/零件不完全对时会这样)，留下会和放上去的零件重叠产生z-fighting，丢掉。
    duplicate = np.zeros(len(wc), dtype=bool)
    for a in instances:
        if a['claimed'] == a['part_tris'] or a['part'] in SKIP_PARTS or a['part'] in WHEEL_PARTS: continue
        m = mesh_of(a['part'])
        tri_pos = m.P[m.tris] @ np.array(a['R']).T + np.array(a['t'])
        flat_pos = tri_pos.reshape(-1, 3)
        cand = np.nonzero(left & ~drop & np.all((wc > flat_pos.min(axis=0) - 1) & (wc < flat_pos.max(axis=0) + 1), axis=1))[0]
        if not len(cand): continue
        surface = sample_surface(tri_pos, 1.0)
        corners = whole.P[whole.tris[cand]]                      # (K,3,3)
        probes = np.concatenate([wc[cand][:, None, :], (corners + wc[cand][:, None, :]) / 2], axis=1)   # 重心 + 重心到三个顶点的中点
        on_surface = np.ones(len(cand), dtype=bool)
        for k in range(probes.shape[1]):
            d = np.sqrt(((probes[:, k, None, :] - surface[None, :, :]) ** 2).sum(axis=2)).min(axis=1)
            on_surface &= d < 1.5
        duplicate[cand[on_surface]] = True
        if on_surface.any():
            print('  duplicate leftovers on %s at (%.0f,%.0f,%.0f): %d tris' % (a['part'], *a['t'], int(on_surface.sum())))
    drop |= duplicate
    keep = np.nonzero(left & ~drop)[0]
    ti_lo, ti_hi = tp.min(axis=0), tp.max(axis=0)
    in_turret = np.all((wc[keep] > ti_lo) & (wc[keep] < ti_hi), axis=1) & (wc[keep][:, 2] > turret_pivot[2])
    uv_data, uv_index = whole.uvs[0]
    extra_mats = []
    for k, ti in enumerate(keep):
        m = whole.mats[whole.mat[ti]]
        if in_turret[k] and m == 'M_T34_Hull_Detail_In': m = TURRET_INTERIOR_MATERIAL
        extra_mats.append(m)
    soup.add(whole.P[whole.tris[keep]], whole.normals[whole.corners[keep]], uv_data[uv_index[whole.corners[keep]]],
             extra_mats, np.where(in_turret, bone_index['turret'], bone_index['root']))
    print('leftover tris from whole mesh: kept %d (turret %d), dropped %d' % (len(keep), int(in_turret.sum()), int((left & drop).sum())))
    soup.finish()

    flat = soup.pos.reshape(-1, 3)
    lo, hi = flat.min(axis=0), flat.max(axis=0)
    body = soup.pos[(soup.bone == 0)].reshape(-1, 3)
    print('assembled: %d tris, bbox x[%.1f,%.1f] y[%.1f,%.1f] z[%.1f,%.1f], materials %s' % (
        len(soup.pos), lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], dict(collections.Counter(soup.mat.tolist()))))
    print('tris per bone group:', dict(collections.Counter(
        ('track' if n.startswith('track') else 'wheel' if n.startswith('wheel') else n) for n in (list(bones)[b] for b in soup.bone.tolist()))))

    # ---- glTF ----
    M = np.array([[1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]])     # UE -> glTF轴交换(另除以100)
    blob = bytearray()
    views, accessors, primitives, gl_materials = [], [], [], []

    def add_view(data, target=None):
        while len(blob) % 4: blob.append(0)
        view = {'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(data)}
        if target: view['target'] = target
        blob.extend(data); views.append(view)
        return len(views) - 1

    def add_acc(view, comp, count, typ, mn=None, mx=None):
        acc = {'bufferView': view, 'componentType': comp, 'count': count, 'type': typ}
        if mn is not None: acc['min'], acc['max'] = mn, mx
        accessors.append(acc)
        return len(accessors) - 1

    mat_order = ['M_T34_Detail', 'M_T34_Hull', 'M_T34_Track', 'M_T34_Hull_In', 'M_T34_Hull_Detail_In', 'M_T34_Turret', 'M_T34_Turret_Detail_In']
    vertex_total = 0
    for name in mat_order:
        sel = np.nonzero(soup.mat == name)[0]
        if not len(sel): continue
        pos = (soup.pos[sel].reshape(-1, 3) @ M.T / 100.0).astype(np.float32)
        nor = soup.nor[sel].reshape(-1, 3) @ M.T
        nor = (nor / np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-9)).astype(np.float32)
        uv = soup.uv[sel].reshape(-1, 2).copy(); uv[:, 1] = 1.0 - uv[:, 1]
        uv = uv.astype(np.float32)
        bone = np.repeat(soup.bone[sel], 3)
        # 合并完全相同的顶点(位置/法线/UV/骨骼都一样)，写索引缓冲：不合并的话导入后的骨骼网格资产有100MB。
        key = np.concatenate([np.round(pos * 100000).astype(np.int64), np.round(nor * 1000).astype(np.int64),
                              np.round(uv * 100000).astype(np.int64), bone[:, None]], axis=1)
        _, first, inverse = np.unique(key, axis=0, return_index=True, return_inverse=True)
        pos, nor, uv, bone = pos[first], nor[first], uv[first], bone[first]
        indices = inverse.reshape(-1).astype(np.uint32)
        vertex_total += len(pos)
        n = len(pos)
        joints = np.zeros((n, 4), dtype=np.uint8); joints[:, 0] = bone
        weights = np.zeros((n, 4), dtype=np.float32); weights[:, 0] = 1.0
        attrs = {
            'POSITION': add_acc(add_view(pos.tobytes(), 34962), 5126, n, 'VEC3', pos.min(axis=0).tolist(), pos.max(axis=0).tolist()),
            'NORMAL': add_acc(add_view(nor.tobytes(), 34962), 5126, n, 'VEC3'),
            'TEXCOORD_0': add_acc(add_view(uv.tobytes(), 34962), 5126, n, 'VEC2'),
            'JOINTS_0': add_acc(add_view(joints.tobytes(), 34962), 5121, n, 'VEC4'),
            'WEIGHTS_0': add_acc(add_view(weights.tobytes(), 34962), 5126, n, 'VEC4'),
        }
        index = add_acc(add_view(indices.tobytes(), 34963), 5125, len(indices), 'SCALAR')
        gl_materials.append({'name': name, 'pbrMetallicRoughness': {'baseColorFactor': [1, 1, 1, 1], 'metallicFactor': 0.0, 'roughnessFactor': 0.8}})
        primitives.append({'attributes': attrs, 'indices': index, 'material': len(gl_materials) - 1})

    def quat(Rg):
        """旋转矩阵 -> 四元数(x,y,z,w)。"""
        tr = Rg[0, 0] + Rg[1, 1] + Rg[2, 2]
        if tr > 0:
            s = math.sqrt(tr + 1.0) * 2
            q = [(Rg[2, 1] - Rg[1, 2]) / s, (Rg[0, 2] - Rg[2, 0]) / s, (Rg[1, 0] - Rg[0, 1]) / s, 0.25 * s]
        elif Rg[0, 0] > Rg[1, 1] and Rg[0, 0] > Rg[2, 2]:
            s = math.sqrt(1.0 + Rg[0, 0] - Rg[1, 1] - Rg[2, 2]) * 2
            q = [0.25 * s, (Rg[0, 1] + Rg[1, 0]) / s, (Rg[0, 2] + Rg[2, 0]) / s, (Rg[2, 1] - Rg[1, 2]) / s]
        elif Rg[1, 1] > Rg[2, 2]:
            s = math.sqrt(1.0 + Rg[1, 1] - Rg[0, 0] - Rg[2, 2]) * 2
            q = [(Rg[0, 1] + Rg[1, 0]) / s, 0.25 * s, (Rg[1, 2] + Rg[2, 1]) / s, (Rg[0, 2] - Rg[2, 0]) / s]
        else:
            s = math.sqrt(1.0 + Rg[2, 2] - Rg[0, 0] - Rg[1, 1]) * 2
            q = [(Rg[0, 2] + Rg[2, 0]) / s, (Rg[1, 2] + Rg[2, 1]) / s, 0.25 * s, (Rg[1, 0] - Rg[0, 1]) / s]
        return [float(v) for v in q]

    names = list(bones)
    glob = {name: (M @ R @ M.T, M @ c / 100.0) for name, (R, c, _) in bones.items()}
    nodes = []
    ibm = bytearray()
    for name in names:
        R, c, parent = bones[name]
        Rg, cg = glob[name]
        if parent is None:
            Rl, cl = Rg, cg
        else:
            Rp, cp = glob[parent]
            Rl, cl = Rp.T @ Rg, Rp.T @ (cg - cp)
        node = {'name': name, 'translation': [float(v) for v in cl]}
        if not np.allclose(Rl, np.eye(3), atol=1e-7): node['rotation'] = quat(Rl)
        nodes.append(node)
        inv = np.eye(4); inv[:3, :3] = Rg.T; inv[:3, 3] = -Rg.T @ cg
        ibm += struct.pack('<16f', *inv.T.reshape(-1).tolist())       # 列主序
    for i, name in enumerate(names):
        parent = bones[name][2]
        if parent is not None: nodes[bone_index[parent]].setdefault('children', []).append(i)
    nodes.append({'name': 'SK_T34', 'mesh': 0, 'skin': 0})
    a_ibm = add_acc(add_view(bytes(ibm)), 5126, len(names), 'MAT4')
    gltf = {
        'asset': {'version': '2.0', 'generator': 'make_tank_glb.py'}, 'scene': 0,
        'scenes': [{'nodes': [0, len(nodes) - 1]}], 'nodes': nodes,
        'skins': [{'joints': list(range(len(names))), 'inverseBindMatrices': a_ibm, 'skeleton': 0}],
        'meshes': [{'name': 'SK_T34', 'primitives': primitives}], 'materials': gl_materials,
        'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}],
    }
    js = json.dumps(gltf, separators=(',', ':')).encode('utf-8')
    while len(js) % 4: js += b' '
    while len(blob) % 4: blob.append(0)
    total = 12 + 8 + len(js) + 8 + len(blob)
    with open(OUT, 'wb') as fp:
        fp.write(struct.pack('<4sII', b'glTF', 2, total))
        fp.write(struct.pack('<I4s', len(js), b'JSON')); fp.write(js)
        fp.write(struct.pack('<I4s', len(blob), b'BIN\0')); fp.write(blob)
    print('wrote %s (%.1f MB, %d bones, %d primitives, %d vertices after welding)' % (OUT, total / 1048576, len(names), len(primitives), vertex_total))

    # 简单碰撞用的三个盒体(模型坐标，轴对齐)：车体(root，含轮子和履带，底面抬到车底高度让悬挂有行程)、
    # 炮塔(turret骨骼上除主炮以外的几何)、炮管(gun骨骼上炮盾前面那一段)。make_tank_physics.py读它建物理资产。
    bone_names = np.array(names)[soup.bone]
    tri_lo, tri_hi = soup.pos.min(axis=1), soup.pos.max(axis=1)

    def box_of(mask, clip_lo=None):
        mn, mx = tri_lo[mask].min(axis=0), tri_hi[mask].max(axis=0)
        if clip_lo is not None: mn = np.maximum(mn, clip_lo)
        return {'center': [round(float(v), 1) for v in (mn + mx) / 2], 'half_extent': [round(float(v), 1) for v in (mx - mn) / 2]}
    is_running_gear = np.char.startswith(bone_names, 'wheel') | np.char.startswith(bone_names, 'track')
    hull_mask = (bone_names == 'root') | is_running_gear
    belly = float(tri_lo[(bone_names == 'root') & (soup.mat == 'M_T34_Hull')][:, 2].min())   # 车体壳最低处=车底
    turret_mask = bone_names == 'turret'
    turret_front = float(tri_hi[turret_mask][:, 0].max())
    barrel_mask = (bone_names == 'gun') & (tri_lo[:, 0] > turret_front + 30)     # 炮盾前面30cm往前=纯炮管
    gun_box = box_of(barrel_mask)
    # 炮管盒从炮塔前沿接到炮口。
    x0, x1 = turret_front, gun_box['center'][0] + gun_box['half_extent'][0]
    gun_box['center'][0], gun_box['half_extent'][0] = round((x0 + x1) / 2, 1), round((x1 - x0) / 2, 1)
    collision = {
        'root': box_of(hull_mask, clip_lo=np.array([-1e9, -1e9, belly])),
        'turret': box_of(turret_mask),
        'gun': gun_box,
    }
    print('collision boxes (center / half extent): ' + ' | '.join('%s %s / %s' % (k, v['center'], v['half_extent']) for k, v in collision.items()))

    rig = {
        'collision': collision,
        'bones': {name: [round(float(v), 2) for v in bones[name][1]] for name in names if not name.startswith('track')},
        'wheels': rig_wheels, 'track_links_per_side': link_count, 'track_stride': 2,
        'bbox': {'min': [round(float(v), 1) for v in lo], 'max': [round(float(v), 1) for v in hi]},
        'body_bbox': {'min': [round(float(v), 1) for v in body.min(axis=0)], 'max': [round(float(v), 1) for v in body.max(axis=0)]},
        'materials': [m['name'] for m in gl_materials],
    }
    json.dump(rig, open(os.path.join(tg.RIG_DIR, 'rig.json'), 'w', encoding='utf-8'), indent=1)

    # ---- 预览 ----
    def layer(mask, col):
        idx = np.nonzero(mask)[0]
        return (soup.pos[idx].reshape(-1, 3), np.arange(len(idx) * 3).reshape(-1, 3), col)
    bn = np.array([names[b] for b in soup.bone.tolist()])
    is_track = np.char.startswith(bn, 'track'); is_wheel = np.char.startswith(bn, 'wheel')
    layers = [layer(bn == 'root', (120, 120, 120)), layer(is_track, (90, 160, 255)), layer(is_wheel, (255, 170, 60)),
              layer(bn == 'turret', (90, 220, 120)), layer(bn == 'gun', (255, 90, 90))]
    tg.render([('side', layers, 'side'), ('top', layers, 'top')], os.path.join(tg.RIG_DIR, 'preview_assembled.png'), size=1300)
    # 炮塔顶特写：新模型(绿) vs 原整车(灰)的侧视和俯视，看天线没了、舱盖盖上了。
    zone_new = np.all((soup.pos.mean(axis=1) > [-210, -115, 240]) & (soup.pos.mean(axis=1) < [110, 125, 540]), axis=1)
    zone_old = np.all((wc > [-210, -115, 240]) & (wc < [110, 125, 540]), axis=1)
    old = (whole.P, whole.tris[zone_old], (150, 150, 150))
    new = layer(zone_new, (90, 220, 120))
    tg.render([('old side', [old], 'side'), ('new side', [new], 'side'), ('old top', [old], 'top'), ('new top', [new], 'top')],
              os.path.join(tg.RIG_DIR, 'preview_turret_roof.png'), size=800)


if __name__ == '__main__':
    main()
