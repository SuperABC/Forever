# 坦克零件检查(只读，2026-12-10)：打印整车网格和各零件的材质/连通块统计，回答make_tank_glb.py要用的几个问题：
# 整车里各零件能不能按形状对上、履带是不是一块块独立的、履带UV怎么铺。先跑export_tank_parts.py。
#   python -X utf8 inspect_tank.py
import collections
import json
import os

import numpy as np

import tank_geom as tg

parts = json.load(open(os.path.join(tg.RIG_DIR, 'parts.json'), encoding='utf-8'))
whole = tg.load('SM_T-34-85')
print('whole: verts %d tris %d mats %s' % (len(whole.P), len(whole.tris), whole.mats))
print('whole bbox', whole.P.min(axis=0).round(1), whole.P.max(axis=0).round(1))
label, n = tg.components(whole)
print('whole components:', n)
cnt = np.bincount(label)
cen = whole.centroids()
by_mat = collections.Counter()
for c in range(n):
    m = whole.mats[whole.mat[np.nonzero(label == c)[0][0]]]
    by_mat[m] += 1
print('components per material:', dict(by_mat))
big = np.argsort(-cnt)[:25]
for c in big:
    ti = np.nonzero(label == c)[0]
    P = whole.P[np.unique(whole.tris[ti])]
    print('  comp %4d tris %6d mat %-24s center %s size %s' % (c, cnt[c], whole.mats[whole.mat[ti[0]]], P.mean(axis=0).round(1), (P.max(axis=0) - P.min(axis=0)).round(1)))

print()
for info in parts['meshes']:
    name = info['name']
    if name == 'SM_T-34-85': continue
    m = tg.load(name)
    lab, k = tg.components(m)
    c2 = np.bincount(lab)
    print('%-26s tris %6d comps %4d biggest %s mats %s' % (name, len(m.tris), k, sorted(c2.tolist(), reverse=True)[:6], m.mats))

# 履带：连通块大小分布、UV范围。
for side in ('SM_T34_Track_L', 'SM_T34_Track_R'):
    m = tg.load(side)
    lab, k = tg.components(m)
    c2 = np.bincount(lab)
    hist = collections.Counter(c2.tolist())
    print(side, 'components', k, 'size histogram', sorted(hist.items(), key=lambda kv: -kv[1])[:8])
    uv, uvi = m.uvs[0]
    cu = uv[uvi]
    print('  uv range u[%.3f,%.3f] v[%.3f,%.3f]' % (cu[:, 0].min(), cu[:, 0].max(), cu[:, 1].min(), cu[:, 1].max()))
    # 每个连通块的UV包围盒是不是都一样(=所有履带板共用同一块贴图)。
    boxes = collections.Counter()
    for c in range(k):
        ti = np.nonzero(lab == c)[0]
        if c2[c] < 20: continue
        q = uv[uvi[m.corners[ti].reshape(-1)]]
        boxes[tuple(np.round(np.concatenate([q.min(axis=0), q.max(axis=0)]), 2))] += 1
    print('  distinct uv boxes among components:', len(boxes), boxes.most_common(4))
