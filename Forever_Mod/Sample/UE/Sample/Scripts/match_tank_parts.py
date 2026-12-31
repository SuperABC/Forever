# 坦克零件配准(2026-12-10)：在整车网格SM_T-34-85里找出每个零件的所有实例(旋转R、平移t、是否镜像)，
# 并把整车的每个三角形归到某个零件实例。演示地图里零件只是排开展示，装配位置只能这样从整车里反推。
# 做法：零件里挑几个大的不等边三角形当种子，按三条边长在整车里找同形三角形，一对三角形就定出一个刚体变换(正/镜像各一个)，
# 用"零件全部三角形重心变换后落在整车三角形重心上的比例"打分，够高就认作一个实例并认领那些三角形。
# 输出 Saved/TankRig/assembly.json(实例表) 和 assembly_claims.npy(整车每个三角形的实例号，-1=没认领)。
#   python -X utf8 match_tank_parts.py
import collections
import json
import os

import numpy as np

import tank_geom as tg

CELL = 0.25          # 重心哈希格(cm)
OFF = 1 << 20
ACCEPT = 0.80        # 重心命中比例达到它才算一个实例
PART_ORDER = [       # 先大件后小件；同形零件(EX_4/7/8等)谁先认领都行
    'SM_T34_Hull', 'SM_T34_Hull_In', 'SM_T34_Hull_In_Detail', 'SM_T34_Turret', 'SM_T34_Turret_In', 'SM_T34_Turret_In_Detail',
    'SM_T34_MainGun', 'SM_T34_Track_L', 'SM_T34_Track_R', 'SM_T34_Wheel_2_L', 'SM_T34_Wheel_1_L', 'SM_T34_Wheel_3_L',
    'SM_T34_Hatch_1', 'SM_T34_Hatch_2', 'SM_T34_Hatch_3', 'SM_T34_Hatch_4', 'SM_T34_Hatch_5', 'SM_T34_Hatch_6',
    'SM_T34_Ex_10'] + ['SM_T34_EX_%d' % i for i in (1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 15, 16, 17)]


def pack(C, shift=0.0):
    q = np.floor((C + shift) / CELL).astype(np.int64) + OFF
    return (q[:, 0] << 42) | (q[:, 1] << 21) | q[:, 2]


def tri_keys(P, tris):
    """每个三角形：三条边长(按顶点对边排序后的顶点顺序)，用于找同形三角形。返回(排序后的边长(N,3), 重排后的顶点下标(N,3))。"""
    a, b, c = P[tris[:, 0]], P[tris[:, 1]], P[tris[:, 2]]
    opp = np.stack([np.linalg.norm(b - c, axis=1), np.linalg.norm(c - a, axis=1), np.linalg.norm(a - b, axis=1)], axis=1)
    order = np.argsort(opp, axis=1)
    return np.take_along_axis(opp, order, axis=1), np.take_along_axis(tris, order, axis=1)


def frame(p0, p1, p2):
    e1 = p1 - p0; e1 /= np.linalg.norm(e1)
    n = np.cross(p1 - p0, p2 - p0); n /= np.linalg.norm(n)
    e2 = np.cross(n, e1)
    return np.stack([e1, e2, n], axis=1)


def main():
    whole = tg.load('SM_T-34-85')
    wc = whole.centroids()
    keys0, keys1 = pack(wc), pack(wc, CELL / 2)
    index0, index1 = collections.defaultdict(list), collections.defaultdict(list)
    for ti, (k0, k1) in enumerate(zip(keys0.tolist(), keys1.tolist())):
        index0[k0].append(ti); index1[k1].append(ti)
    claim = np.full(len(whole.tris), -1, dtype=np.int64)
    w_len, w_ord = tri_keys(whole.P, whole.tris)
    w_hash = collections.defaultdict(list)
    for ti, L in enumerate(np.round(w_len / 0.05).astype(np.int64).tolist()):
        w_hash[tuple(L)].append(ti)

    def lookup(C):
        """变换后的重心 -> 整车三角形下标(找不到-1)。两套错开半格的哈希都查。"""
        out = np.full(len(C), -1, dtype=np.int64)
        for keys, index, shift in ((pack(C), index0, 0.0), (pack(C, CELL / 2), index1, CELL / 2)):
            for i, k in enumerate(keys.tolist()):
                if out[i] >= 0: continue
                cand = index.get(k)
                if cand:
                    for ti in cand:
                        if np.abs(wc[ti] - C[i]).max() < CELL:
                            out[i] = ti; break
        return out

    set0, set1 = np.sort(keys0), np.sort(keys1)

    def score(C):
        h0 = np.isin(pack(C), set0, assume_unique=False)
        h1 = np.isin(pack(C, CELL / 2), set1, assume_unique=False)
        return float((h0 | h1).mean())

    # 第一遍：每个零件收集所有候选实例(不认领)，同一个位置只留得分最高的那个变换。
    # 不能"第一个过线的就认"：轮子、油桶这类近似旋转对称的零件，转错角度也能过线，外形几乎一样的零件(EX_13/EX_16)也会互相冒认，
    # 那样没对上的原三角形会被make_tank_glb.py当成零碎几何留下，和放上去的零件重叠(z-fighting，2026-12-10用户发现)。
    candidates = []
    parts_cache = {}
    for part_name in PART_ORDER:
        part = tg.load(part_name)
        parts_cache[part_name] = part
        pc = part.centroids()
        sample = pc[np.linspace(0, len(pc) - 1, min(len(pc), 400)).astype(int)]
        center = pc.mean(axis=0)
        p_len, p_ord = tri_keys(part.P, part.tris)
        area = part.areas()
        scalene = (p_len[:, 1] - p_len[:, 0] > 0.05 * p_len[:, 2]) & (p_len[:, 2] - p_len[:, 1] > 0.05 * p_len[:, 2])
        seeds = [int(i) for i in np.argsort(-area) if scalene[i]][:12]
        best = {}
        for seed in seeds:
            L = np.round(p_len[seed] / 0.05).astype(np.int64)
            cands = []
            for d0 in (-1, 0, 1):
                for d1 in (-1, 0, 1):
                    for d2 in (-1, 0, 1):
                        cands += w_hash.get((L[0] + d0, L[1] + d1, L[2] + d2), [])
            A = part.P[p_ord[seed]]
            FA = frame(A[0], A[1], A[2])
            for wt in cands:
                B = whole.P[w_ord[wt]]
                FB = frame(B[0], B[1], B[2])
                for mirror in (False, True):
                    FBm = FB * np.array([1.0, 1.0, -1.0]) if mirror else FB
                    R = FBm @ FA.T
                    t = B[0] - A[0] @ R.T
                    if score(sample @ R.T + t) < ACCEPT - 0.1: continue
                    full = score(pc @ R.T + t)
                    if full < ACCEPT: continue
                    key = tuple(np.round((center @ R.T + t) / 2.0).astype(int).tolist())
                    if key not in best or full > best[key][0]:
                        best[key] = (full, len(pc), part_name, R, t, mirror)
        candidates += list(best.values())
        print('%-26s candidate locations %2d best scores %s' % (part_name, len(best), sorted([round(b[0], 3) for b in best.values()], reverse=True)[:14]))

    # 第二遍：全部候选按得分从高到低认领；位置已经被别的(更匹配的)零件占了的跳过。
    candidates.sort(key=lambda c: (-c[0], -c[1]))
    instances = []
    for full, count, part_name, R, t, mirror in candidates:
        pc = parts_cache[part_name].centroids()
        hit = lookup(pc @ R.T + t)
        ok = hit[hit >= 0]
        ok = ok[claim[ok] < 0]
        if len(ok) < 0.6 * count: continue
        claim[ok] = len(instances)
        instances.append({'part': part_name, 'R': R.tolist(), 't': t.tolist(), 'mirror': bool(mirror),
                          'claimed': int(len(ok)), 'part_tris': int(count)})
    for part_name in PART_ORDER:
        mine = [i for i in instances if i['part'] == part_name]
        print('%-26s instances %2d %s' % (part_name, len(mine), ['t=(%.0f,%.0f,%.0f)%s %d/%d' % (
            *i['t'], ' mirror' if i['mirror'] else '', i['claimed'], i['part_tris']) for i in mine][:14]))
    left = np.nonzero(claim < 0)[0]
    print('unclaimed tris: %d of %d' % (len(left), len(whole.tris)))
    if len(left):
        by = collections.Counter(whole.mats[m] for m in whole.mat[left])
        print('  by material', dict(by))
        c = wc[left]
        print('  bbox', c.min(axis=0).round(1), c.max(axis=0).round(1))
    json.dump(instances, open(os.path.join(tg.RIG_DIR, 'assembly.json'), 'w', encoding='utf-8'), indent=1)
    np.save(os.path.join(tg.RIG_DIR, 'assembly_claims.npy'), claim)


if __name__ == '__main__':
    main()
