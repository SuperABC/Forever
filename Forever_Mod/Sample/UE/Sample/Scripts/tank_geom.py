# 坦克拼装用的几何工具(2026-12-10)：读UE导出的静态网格FBX成numpy数组、按位置焊接后求连通块、刚体配准、正交投影预览图。
# 被inspect_tank.py / make_tank_glb.py使用。FBX解析复用Forever_UE/Tools/Internal/VehicleRig/fbxparse.py。
# 坐标：全部用UE坐标(厘米，x前、y右、z上)；FBX里的y是UE的-y(同make_vehicle_glb.py)。
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', '..', '..', '..', '..', 'Forever_UE', 'Tools', 'Internal', 'VehicleRig')))
import fbxparse  # noqa: E402

RIG_DIR = os.path.normpath(os.path.join(HERE, '..', 'Saved', 'TankRig'))


class Mesh:
    """P顶点(Nv,3)；tris三角形的顶点下标(Nt,3)；corners三角形三个角在PolygonVertex里的序号(Nt,3)，法线/UV按它索引；
    mat每个三角形的材质槽下标；mats槽名；normals(Nc,3)；uvs=[(uv(Nu,2), uvidx(Nc,))]。"""

    def __init__(self, name, P, tris, corners, mat, mats, normals, uvs):
        self.name, self.P, self.tris, self.corners, self.mat, self.mats, self.normals, self.uvs = name, P, tris, corners, mat, mats, normals, uvs

    def centroids(self):
        return self.P[self.tris].mean(axis=1)

    def areas(self):
        a, b, c = self.P[self.tris[:, 0]], self.P[self.tris[:, 1]], self.P[self.tris[:, 2]]
        return 0.5 * np.linalg.norm(np.cross(b - a, c - a), axis=1)


def load(name):
    path = name if os.path.isabs(name) else os.path.join(RIG_DIR, name + '.fbx')
    root, _ = fbxparse.parse(path)
    obj = root.first('Objects')
    geom = obj.find('Geometry')[0]
    model = obj.find('Model')[0] if obj.find('Model') else None
    V = np.array(geom.first('Vertices').props[0], dtype=np.float64).reshape(-1, 3)
    PV = geom.first('PolygonVertexIndex').props[0]
    mats_by_id = {m.props[0]: m.props[1].split('\x00')[0] for m in obj.find('Material')}
    order = []
    for c in root.first('Connections').children:
        if c.props[0] == 'OO' and c.props[1] in mats_by_id and (model is None or c.props[2] == model.props[0]):
            order.append(mats_by_id[c.props[1]])
    lem = geom.first('LayerElementMaterial')
    matidx = lem.first('Materials').props[0] if lem else [0]
    ln = geom.first('LayerElementNormal')
    normals = np.array(ln.first('Normals').props[0], dtype=np.float64).reshape(-1, 3)
    assert ln.first('MappingInformationType').props[0] == 'ByPolygonVertex', ln.first('MappingInformationType').props[0]
    nidx = ln.first('NormalsIndex')
    if nidx is not None and ln.first('ReferenceInformationType').props[0] != 'Direct':
        normals = normals[np.array(nidx.props[0])]
    uvs = []
    for le in geom.find('LayerElementUV')[:2]:
        uv = np.array(le.first('UV').props[0], dtype=np.float64).reshape(-1, 2)
        uvs.append((uv, np.array(le.first('UVIndex').props[0], dtype=np.int64)))
    tris, corners, mat = [], [], []
    cur, cur_c, corner, poly = [], [], 0, 0
    same = len(matidx) == 1
    for i in PV:
        cur_c.append(corner); corner += 1
        if i < 0:
            cur.append(~i)
            m = matidx[0] if same else matidx[poly]
            for k in range(1, len(cur) - 1):
                tris.append((cur[0], cur[k], cur[k + 1])); corners.append((cur_c[0], cur_c[k], cur_c[k + 1])); mat.append(m)
            cur, cur_c = [], []
            poly += 1
        else:
            cur.append(i)
    P = V * np.array([1.0, -1.0, 1.0])
    normals = normals * np.array([1.0, -1.0, 1.0])
    return Mesh(os.path.basename(path)[:-4], P, np.array(tris, dtype=np.int64), np.array(corners, dtype=np.int64),
                np.array(mat, dtype=np.int64), order, normals, uvs)


def weld(P, decimals=1):
    """按位置焊接(四舍五入到0.1cm)：返回每个顶点的焊接后编号。"""
    q = np.round(P, decimals)
    _, inv = np.unique(q, axis=0, return_inverse=True)
    return inv.reshape(-1)


def components(mesh, decimals=1, tri_mask=None):
    """按焊接后的顶点连通性分块：返回每个三角形的块号(没参与的为-1)和块数。"""
    w = weld(mesh.P, decimals)
    parent = np.arange(w.max() + 1)

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    idx = np.arange(len(mesh.tris)) if tri_mask is None else np.nonzero(tri_mask)[0]
    wt = w[mesh.tris]
    for ti in idx:
        a, b, c = wt[ti]
        ra, rb, rc = find(a), find(b), find(c)
        if ra != rb: parent[ra] = rb
        rb = find(b)
        if rc != rb: parent[rc] = rb
    label = np.full(len(mesh.tris), -1, dtype=np.int64)
    roots = {}
    for ti in idx:
        r = find(wt[ti][0])
        label[ti] = roots.setdefault(r, len(roots))
    return label, len(roots)


def signature(P):
    """刚体变换不变的形状签名：顶点数 + 协方差的三个特征值开方(降序) + 到质心的最大距离。"""
    c = P.mean(axis=0)
    d = P - c
    ev = np.sqrt(np.maximum(np.linalg.eigvalsh(d.T @ d / len(P)), 0))[::-1]
    return len(P), ev, float(np.linalg.norm(d, axis=1).max())


def kabsch(A, B, allow_mirror=False):
    """求R,t使 A@R.T + t ≈ B (A、B是逐点对应的(N,3))。allow_mirror时允许镜像(det=-1)。返回R,t,均方根误差。"""
    ca, cb = A.mean(axis=0), B.mean(axis=0)
    H = (A - ca).T @ (B - cb)
    U, S, Vt = np.linalg.svd(H)
    d = np.sign(np.linalg.det(Vt.T @ U.T))
    D = np.diag([1.0, 1.0, 1.0 if allow_mirror else d])
    R = Vt.T @ D @ U.T
    t = cb - ca @ R.T
    err = np.sqrt(((A @ R.T + t - B) ** 2).sum(axis=1).mean())
    return R, t, float(err)


def render(views, out, size=1400, title=None):
    """正交投影线框预览。views=[(名字, [(P(N,3), tris(M,3), (r,g,b)), ...], 投影轴)]，投影轴'top'(看xy)/'side'(看xz)/'front'(看yz)。"""
    from PIL import Image, ImageDraw
    cell = size
    img = Image.new('RGB', (cell * len(views), cell), (18, 18, 18))
    dr = ImageDraw.Draw(img)
    for vi, (name, layers, axis) in enumerate(views):
        ax = {'top': (0, 1), 'side': (0, 2), 'front': (1, 2)}[axis]
        allp = np.concatenate([P[np.unique(t)] for P, t, _ in layers if len(t)])
        lo, hi = allp[:, ax].min(axis=0), allp[:, ax].max(axis=0)
        scale = (cell - 60) / max(hi - lo)
        ox = vi * cell + 30

        def proj(p):
            u = (p[..., ax[0]] - lo[0]) * scale + ox
            v = (hi[1] - p[..., ax[1]]) * scale + 30 if axis != 'top' else (p[..., ax[1]] - lo[1]) * scale + 30
            return u, v
        for P, tris, col in layers:
            if not len(tris): continue
            step = max(1, len(tris) // 40000)
            T = P[tris[::step]]
            u, v = proj(T)
            for k in range(len(T)):
                dr.polygon([(u[k, 0], v[k, 0]), (u[k, 1], v[k, 1]), (u[k, 2], v[k, 2])], outline=col)
        dr.text((ox, 8), name, fill=(255, 255, 255))
    if title: dr.text((30, cell - 20), title, fill=(200, 200, 200))
    img.save(out)
