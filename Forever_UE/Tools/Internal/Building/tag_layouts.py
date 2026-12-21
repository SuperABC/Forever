# 按结构给 .layout 的墙、地板、天花板打六面标签。规则见 README.md“标签”，每族模板的结构表在 structures.py。
#   墙：     朝外的面 outside_<结构>，朝屋里的面 inside_<空间>；有一面朝外时，两端和上下面跟朝外的走，否则跟自己屋里那面走；
#            女儿墙(两面都露天)六面 outside_<结构>，顶面 coping
#   地板：   顶面 floor_<空间>(露天处 roof/terrace/pavement...)，外露的侧边 outside_<结构>，底面 soffit
#   天花板： 底面 ceiling_<空间>(屋外的挑檐 soffit)，外露的侧边 outside_<结构>，顶面 roof
# 横跨几种空间的地板/天花板自动切开(切线都是已有元素的边，按比例+偏移精确表示)。
# 用法： python tag_layouts.py [--write] [模板名前缀...]      不带 --write 只检查、不写文件
# 输出 "!!" 开头的是要人看的问题：一面墙跨了两个结构、找不到结构、不同尺寸下切线顺序不一致。
import functools
import os
import sys
import time
from collections import Counter

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout_io import SIDES, dump, load, slab_faces, slab_item, solve  # noqa: E402

LAYOUTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Resource", "Layouts")
KINDS = (("stairs", "T"), ("elevators", "E"), ("ramps", "P"), ("corridors", "C"), ("singles", "S"), ("rows", "R"))
OPPOSITE = {0: 1, 1: 0, 2: 3, 3: 2}
PROBE = 0.02                # 离墙线这么远取样(地图单位，20厘米)
OPEN_SPACES = {"roof": "roof", "terrace": "terrace", "stall": "floor_stall", "yard": "yard", "open": None}     # 露天/敞开的空间 -> 地面标签(None=沿用原标签或pavement)


WINDOW_TOP = 0.04     # 住宅小窗的窗顶离天花板的距离(地图单位，=0.4米；原来手搭的是1米)
DOOR_HEIGHT = 0.3     # 门洞高(地图单位，=3米)：门网格按3米做，层高更高时不把门拉长
# 带侧板/亮子的门(网格不是纯门板)：门洞固定成这么大(宽, 高；地图单位，1=10米)，以原洞口中心为中心改宽。用户 2026-12-18 定：
# 单开(两侧有侧板)3米宽，双开4米宽，上面有亮子的一律4米高。纯门板的住宅门(home)和车库门不改。层高不够4米的Core会裁到天花板。
DOOR_SIZE = {"room": (0.3, 0.4), "office": (0.3, 0.4), "terrace": (0.3, 0.4), "exit": (0.3, 0.4), "entrance": (0.4, 0.4)}


class Element:
    def __init__(self, key, kind, index, data, garage):
        self.key, self.data, self.label = key, data, "%s%d" % (kind, index)
        self.walls = [0, 1, 2, 3] if key in ("singles", "rows") else list(data.get("walls", []))
        self.space = {"T": "stair", "E": "elevator", "P": "garage", "C": "corridor"}.get(kind, "room")
        if garage and kind not in "TE":
            self.space = "garage"
        self.outdoor = False


class Void:
    """室内空洞(中庭、楼梯井上空)：没有元素，但不是室外。"""
    key, label, walls, outdoor = "void", "空洞", (), False

    def __init__(self, where, space):
        self.where, self.space = where, space


class Template:
    def __init__(self, name, family):
        self.name, self.family = name, family
        self.suffix = name[len(family["prefix"]):]
        self.path = os.path.join(LAYOUTS, name + ".layout")
        self.data = load(self.path)
        self.sizes = family["sizes"]
        self.underground = self.suffix[:1] in ("p", "b") and not self.suffix.startswith("b_")
        self.ground = self.suffix.startswith("fg") or self.suffix.endswith("_f1") or family.get("ground", False)
        self.garage = self.suffix[:1] == "p" or self.suffix in family.get("garage", ())
        self.elements = [Element(key, kind, i, e, self.garage) for key, kind in KINDS for i, e in enumerate(self.data.get(key, []))]
        self.by_label = {e.label: e for e in self.elements}
        self.problems, self.notes = [], []
        for pattern, table in family.get("spaces", {}).items():
            if pattern in ("*", self.suffix):
                for label, space in table.items():
                    for one in label.split():
                        if one in self.by_label:
                            self.by_label[one].space = space
        for e in self.elements:
            e.outdoor = e.space in OPEN_SPACES
        self.rects = {size: {e.label: solve(e.data["rect"], *size) for e in self.elements} for size in self.sizes}
        self.voids = [Void(where, space) for pattern, items in family.get("voids", {}).items() if pattern in ("*", self.suffix) for where, space in items]
        if family.get("auto_outdoor", True):
            self.find_outdoor()
        for label in family.get("indoor", {}).get(self.suffix, "").split():
            self.by_label[label].outdoor = False

    # ---------------------------------------------------------- 取样
    def at(self, size, x, y, skip=None):
        """(x, y)处最小的那个元素(楼梯间压在走廊里时取楼梯间)；室内空洞返回Void；什么都没有(室外)返回None。"""
        best, area = None, 1e18
        for e in self.elements:
            if e is skip:
                continue
            r = self.rects[size][e.label]
            if r[0] - 1e-5 <= x <= r[2] + 1e-5 and r[1] - 1e-5 <= y <= r[3] + 1e-5:
                a = (r[2] - r[0]) * (r[3] - r[1])
                if a < area - 1e-6:
                    best, area = e, a
        if best is None:
            for void in self.voids:
                r = self.union(size, void.where) if isinstance(void.where, str) else solve(void.where, *size)
                if r is not None and r[0] <= x <= r[2] and r[1] <= y <= r[3]:
                    return void
        return best

    def union(self, size, labels):
        """"T0+E0+C2"：这几个元素的外包矩形；缺了任何一个就返回None。"""
        rs = [self.rects[size][label] for label in labels.split("+") if label in self.by_label]
        if len(rs) != labels.count("+") + 1:
            return None
        return min(a[0] for a in rs), min(a[1] for a in rs), max(a[2] for a in rs), max(a[3] for a in rs)

    def is_open(self, e):
        return e is None or e.outdoor

    def structure(self, size, x, y, owner=None):
        """(x, y)属于哪个结构。给了owner时，按元素名写的结构只认它自己(屋面女儿墙从楼梯小屋旁边过，不算小屋的)。"""
        if self.underground:
            return "base"
        if "pillars" in self.family:
            e = self.at(size, x, y)
            if e is not None and e.key == "corridors" and len(e.walls) == 4:
                return self.family["pillars"]
        for entry in self.family["structures"]:
            name, where, only = entry[0], entry[1], entry[2] if len(entry) > 2 else None
            if only is not None and self.suffix not in only:
                continue
            if isinstance(where, str) and owner is not None and owner not in where.split("+"):
                continue
            r = self.union(size, where) if isinstance(where, str) else solve(where, *size)
            if r is None:
                continue
            if r[0] - 1e-4 <= x <= r[2] + 1e-4 and r[1] - 1e-4 <= y <= r[3] + 1e-4:
                return name
        return None

    @staticmethod
    def full_openings(e, d, length):
        """这面墙上从顶开到底的洞口(那一段其实没有墙)，沿墙的区间列表。"""
        spans = []
        for w in list(e.data.get("windows", [])) + list(e.data.get("doors", [])):
            if w.get("direction") != d:
                continue
            for q in w["positions"]:
                if abs(q[2]) < 1e-6 and abs(q[3]) < 1e-6 and abs(q[6] - 1) < 1e-6 and abs(q[7]) < 1e-6:
                    spans.append((q[0] * length + q[1], q[4] * length + q[5]))
        return spans

    @staticmethod
    def is_parapet(e, d):
        """矮墙：有从墙顶往下开、但没开到底的洞口。"""
        return any(w.get("direction") == d and any(abs(q[2]) < 1e-6 and abs(q[3]) < 1e-6 and (abs(q[6] - 1) > 1e-6 or abs(q[7]) > 1e-6) for q in w["positions"])
                   for w in e.data.get("windows", []))

    def wall_points(self, size, e, d, count=33, every=False):
        r = self.rects[size][e.label]
        lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
        pad = min(PROBE, (hi - lo) * 0.2)
        holes = [] if every else self.full_openings(e, d, hi - lo)
        for k in range(count):
            t = lo + pad + (hi - lo - 2 * pad) * k / (count - 1)
            if any(a <= t - lo <= b for a, b in holes):
                continue
            edge = {0: r[0], 1: r[2], 2: r[1], 3: r[3]}[d]
            s = -1 if d in (0, 2) else 1
            thin = min(PROBE, ((r[2] - r[0]) if d < 2 else (r[3] - r[1])) * 0.3)
            yield ((edge - s * thin, t), (edge + s * PROBE, t)) if d < 2 else ((t, edge - s * thin), (t, edge + s * PROBE))

    def find_outdoor(self):
        """走廊有一整面没有墙、外面又什么都没有，就是敞开在室外的(凹口、车道、阳台条)；和它之间没有墙的走廊跟着算。"""
        size = self.sizes[0]
        changed = True
        while changed:
            changed = False
            for e in self.elements:
                if e.key != "corridors" or e.outdoor or self.garage:
                    continue
                for d in range(4):
                    if d in e.walls:
                        continue
                    outs = [self.at(size, *po, skip=e) for _, po in self.wall_points(size, e, d)]
                    blocked = [o for o in outs if o is not None and OPPOSITE[d] in o.walls]
                    if not blocked and outs and all(self.is_open(o) for o in outs):
                        e.outdoor = changed = True
                        break

    def close_shafts(self):
        """房间外墙有一段伸进走廊/楼梯间/电梯间、那边又没有自己的墙时，从里面会看到外墙材质。
        给它补上这面墙(和别处一样，相邻两个元素各有各的墙)：房间墙上的门窗洞照搬过来，通着别的走廊的那一段整段敞开。"""
        size = self.sizes[0]
        if self.underground:
            return
        for e in self.elements:
            if e.key not in ("singles", "rows") or e.outdoor:
                continue
            for d in range(4):
                touched = [self.at(size, *po, skip=e) for _, po in self.wall_points(size, e, d, every=True)]
                if not any(self.is_open(o) and OPPOSITE[d] not in getattr(o, "walls", ()) for o in touched):
                    continue
                for o in {o.label: o for o in touched if o is not None and not o.outdoor and o.key in ("stairs", "elevators", "corridors")}.values():
                    if OPPOSITE[d] not in o.walls:
                        self.add_wall(o, OPPOSITE[d])

    def add_wall(self, o, d):
        size = self.sizes[0]
        beside = [self.at(size, *po, skip=o) for _, po in self.wall_points(size, o, d, every=True)]
        if any(b is None or b.key == "void" for b in beside):
            return
        i = 2 if d < 2 else 0
        c, holes = o.data["rect"], []
        for b in {b.label: b for b in beside}.values():
            r = b.data["rect"]
            span, span_off = r[i + 4] - r[i], r[i + 5] - r[i + 1]
            own, own_off = c[i + 4] - c[i], c[i + 5] - c[i + 1]
            openings = [w for w in list(b.data.get("windows", [])) + list(b.data.get("doors", [])) if w.get("direction") == OPPOSITE[d]]
            if b.key not in ("singles", "rows"):
                openings = [{"positions": [[0, 0, 0, 0, 1, 0, 1, 0]]}]      # 那一段原来是通的，整段敞开
            for w in openings:
                for q in w["positions"]:
                    hole = list(q)
                    for k in (0, 4):                        # 房间墙上的(比例, 偏移) -> 这面墙上的
                        if abs(own) > 1e-9:
                            ratio = (q[k] * span + r[i] - c[i]) / own
                            hole[k] = round(ratio, 5)
                            hole[k + 1] = round(q[k] * span_off + q[k + 1] + r[i + 1] - c[i + 1] - ratio * own_off, 5)
                        else:                               # 这面墙长度是绝对值(比如楼梯井走廊)：按参考尺寸把房间的比例换成绝对偏移
                            axis = size[0 if i == 0 else 1]
                            hole[k] = 0
                            hole[k + 1] = round((r[i] - c[i]) * axis + r[i + 1] - c[i + 1] + q[k] * (span * axis + span_off) + q[k + 1], 5)
                    length = own * size[0 if i == 0 else 1] + own_off
                    lo, hi = hole[0] * length + hole[1], hole[4] * length + hole[5]
                    if hi < 1e-3 or lo > length - 1e-3:
                        continue
                    if lo < 1e-3:                           # 洞口比这面墙还宽(车库里一个大洞同时通楼梯和电梯)，截到墙边
                        hole[0:2] = [0, 0]
                    if hi > length - 1e-3:
                        hole[4:6] = [1, 0]
                    holes.append(hole)
        o.walls = sorted(o.walls + [d])
        o.data["walls"] = o.walls
        if holes:
            o.data.setdefault("windows", []).append({"direction": d, "positions": holes})
        self.notes.append("%s补墙%d(洞%d)" % (o.label, d, len(holes)))

    def carve_parapets(self):
        """楼梯小屋贴着屋面边时，小屋自己的外墙和女儿墙在同一个位置，会闪烁：女儿墙在小屋那一段断开。"""
        size = self.sizes[0]
        for e in self.elements:
            if e.space != "roof":
                continue
            r = e.data["rect"]
            for d in range(4):
                i, o = (2, 0) if d < 2 else (0, 2)
                side = o + (0 if d in (0, 2) else 4)
                huts = [h for h in self.elements if h.key == "corridors" and d in h.walls and h.data["rect"][side:side + 2] == r[side:side + 2]
                        and self.rects[size][h.label][i // 2] >= self.rects[size][e.label][i // 2] - 1e-3 and self.rects[size][h.label][i // 2 + 2] <= self.rects[size][e.label][i // 2 + 2] + 1e-3]
                wins = [w for w in e.data.get("windows", []) if w.get("direction") == d]
                if not huts or len(wins) != 1 or len(wins[0]["positions"]) != 1:
                    continue
                low = wins[0]["positions"][0]
                last = low[4:6]
                if low[:2] != [0, 0] or last not in ([1, 0], [0, round(r[i + 5] - r[i + 1], 5)]):
                    continue
                own, own_off = r[i + 4] - r[i], r[i + 5] - r[i + 1]

                def along(edge):                            # 楼体上的(比例, 偏移) -> 这面墙上的
                    ratio = (edge[0] - r[i]) / own if abs(own) > 1e-9 else 0
                    v = [round(ratio, 5), round(edge[1] - r[i + 1] - ratio * own_off, 5)]
                    end = self.pos(i // 2, r[i + 4:i + 6])
                    return last if all(abs(a - b) < 1e-3 for a, b in zip(self.pos(i // 2, edge), end)) else v
                huts.sort(key=lambda h: self.rects[size][h.label][i // 2])
                cells, at = [], [0, 0]
                for h in huts:
                    a, b = along(h.data["rect"][i:i + 2]), along(h.data["rect"][i + 4:i + 6])
                    if a != at:
                        cells.append([*at, 0, 0, *a, *low[6:8]])
                    cells.append([*a, 0, 0, *b, 1, 0])
                    at = b
                if at != last:
                    cells.append([*at, 0, 0, *last, *low[6:8]])
                wins[0]["positions"] = cells
                self.notes.append("%s墙%d让开%s" % (e.label, d, "+".join(h.label for h in huts)))

    def check_voids(self):
        """被元素完全围住、又没有声明是天井(courts)或室内空洞(voids)的空地，报出来人工定。"""
        if self.suffix in self.family.get("courts", ()):
            return
        W, H = self.sizes[0]
        xs = sorted({round(v, 4) for r in self.rects[self.sizes[0]].values() for v in (r[0], r[2])} | {0, W})
        ys = sorted({round(v, 4) for r in self.rects[self.sizes[0]].values() for v in (r[1], r[3])} | {0, H})
        empty = {(i, j) for i in range(len(xs) - 1) for j in range(len(ys) - 1)
                 if xs[i + 1] - xs[i] > 2e-3 and ys[j + 1] - ys[j] > 2e-3 and self.at(self.sizes[0], (xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2) is None}
        while empty:
            group, queue = set(), [empty.pop()]
            while queue:
                i, j = queue.pop()
                group.add((i, j))
                for n in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
                    if n in empty:
                        empty.remove(n)
                        queue.append(n)
            if not any(i in (0, len(xs) - 2) or j in (0, len(ys) - 2) for i, j in group):
                box = (xs[min(i for i, _ in group)] / W, ys[min(j for _, j in group)] / H, xs[max(i for i, _ in group) + 1] / W, ys[max(j for _, j in group) + 1] / H)
                self.problems.append("%s 内部空洞 x%.3f-%.3f y%.3f-%.3f" % (self.name, box[0], box[2], box[1], box[3]))

    # ---------------------------------------------------------- 门
    def door_tag(self, e, d, q):
        """这个门洞放什么门(标签，对应 Source/Basic/map/door_style.h)；None=只是洞。规则见README.md"门"。"""
        size = self.sizes[0]
        r = self.rects[size][e.label]
        lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
        a, b = sorted((lo + q[0] * (hi - lo) + q[1], lo + q[4] * (hi - lo) + q[5]))
        width, mid = (b - a) * 10.0, (a + b) / 2            # 米
        if abs(q[6] - 1) > 1e-6 or abs(q[7]) > 1e-6:
            return None                                     # 没开到地面，不是门
        if e.key in ("stairs", "elevators", "ramps") or e.outdoor or e.space in ("balcony", "garage", "stall", "yard"):
            return None
        edge = {0: r[0], 1: r[2], 2: r[1], 3: r[3]}[d]
        step = -PROBE if d in (0, 2) else PROBE
        o = self.at(size, *((edge + step, mid) if d < 2 else (mid, edge + step)), skip=e)
        if isinstance(o, Void):
            return None
        outside = o is None or o.outdoor
        if o is not None and o.space == "balcony":
            return None                                     # 阳台不装门
        if outside and o is not None and o.space in ("terrace", "roof"):
            return "terrace" if width <= 3.05 else None
        public = e.key == "corridors" or e.space in ("lobby", "market")
        if outside:
            if public:
                return "exit" if width <= 2.65 else "entrance" if width <= 6.05 else None
            return self.family.get("door", "room") if width <= 2.65 else None
        if e.key == "corridors":
            return None                                     # 走廊之间、走廊通房间(门算房间的)
        return self.family.get("door", "room") if width <= 2.65 else None

    def vehicle_hole(self, e, d, q):
        """车行导航从这个洞口过(车行节点落在洞口上，或车行线段/节点连线穿过洞口)：这是车走的口子，不装门。"""
        size = self.sizes[0]
        nav = self.data.get("vehicleNavigation") or {}
        W, H = size
        pt = lambda p: (p[0] * W + p[1], p[2] * H + p[3])
        nodes = [pt(n["position"]) for n in nav.get("nodes", [])]
        segs = [(pt(l["begin"]), pt(l["end"])) for l in nav.get("lines", [])]
        segs += [(nodes[c["begin"]["idx"]], nodes[c["end"]["idx"]]) for c in nav.get("connections", [])
                 if c["begin"]["type"] == "node" and c["end"]["type"] == "node"]
        r = self.rects[size][e.label]
        lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
        a, b = sorted((lo + q[0] * (hi - lo) + q[1], lo + q[4] * (hi - lo) + q[5]))
        edge = {0: r[0], 1: r[2], 2: r[1], 3: r[3]}[d]
        along = (lambda p: p[1]) if d < 2 else (lambda p: p[0])
        across = (lambda p: p[0]) if d < 2 else (lambda p: p[1])
        for p in nodes:
            if abs(across(p) - edge) <= PROBE and a - 1e-6 <= along(p) <= b + 1e-6:
                return True
        for p0, p1 in segs:
            u0, u1 = across(p0) - edge, across(p1) - edge
            if u0 * u1 < 0:
                t = u0 / (u0 - u1)
                if a - 1e-6 <= along(p0) + t * (along(p1) - along(p0)) <= b + 1e-6:
                    return True
        return False

    def inner_side(self, e, d, q):
        """d 面上洞口 q 的中点往墙外探一点，另一侧是不是室内元素。"""
        size = self.sizes[0]
        r = self.rects[size][e.label]
        lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
        mid = (lo + q[0] * (hi - lo) + q[1] + lo + q[4] * (hi - lo) + q[5]) / 2
        edge = {0: r[0], 1: r[2], 2: r[1], 3: r[3]}[d]
        step = -PROBE if d in (0, 2) else PROBE
        o = self.at(size, *((edge + step, mid) if d < 2 else (mid, edge + step)), skip=e)
        return o is not None and not isinstance(o, Void) and not o.outdoor and o.space not in ("balcony", "terrace", "roof", "yard")

    def hole_width(self, e, d, q):
        """洞沿墙的宽度(地图单位，取第一个尺寸)。"""
        r = self.rects[self.sizes[0]][e.label]
        lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
        return abs((q[4] - q[0]) * (hi - lo) + q[5] - q[1])

    def resize_door(self, e, d, q, size, others):
        """门洞以中心为中心改成 size=(宽, 高)：不碰同一面墙上别的洞；高从地板起。
        放不下(会碰到别的洞)就只改高度。返回 (新q, 宽度是否改成了)。"""
        q = list(q)
        q[2:4] = [1, -size[1]]
        # 中心=两端的平均(相对系数和绝对偏移各自平均，洞宽随模板尺寸变的也一样)，两边各伸出半宽(绝对值)。
        r = self.rects[self.sizes[0]][e.label]
        span = (r[3] - r[1]) if d < 2 else (r[2] - r[0])
        sign = 1 if (q[4] - q[0]) * span + (q[5] - q[1]) >= 0 else -1
        rel, off = round((q[0] + q[4]) / 2, 6), (q[1] + q[5]) / 2
        wide = [rel, round(off - sign * size[0] / 2, 4)] + q[2:4] + [rel, round(off + sign * size[0] / 2, 4)] + q[6:]
        for sz in self.sizes:
            r = self.rects[sz][e.label]
            lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
            a, b = sorted((lo + wide[0] * (hi - lo) + wide[1], lo + wide[4] * (hi - lo) + wide[5]))
            for o in others:
                oa, ob = sorted((lo + o[0] * (hi - lo) + o[1], lo + o[4] * (hi - lo) + o[5]))
                if a < ob - 1e-6 and oa < b - 1e-6:
                    return q, False
        return wide, True

    def tag_doors(self):
        counts = Counter()
        if self.family.get("keep_doors"):
            return counts
        for e in self.elements:
            entries = []
            for entry in e.data.get("doors", []):
                runs = []                                   # 同一条里标签不同的门洞拆开，保持原来的先后顺序
                d = entry["direction"]
                others = [o for w in list(e.data.get("doors", [])) + list(e.data.get("windows", [])) if w.get("direction") == d for o in w["positions"] if o is not None]
                for q in entry["positions"]:
                    orig = q
                    tag = self.door_tag(e, d, q)
                    prev = entry.get("tag")
                    if prev in DOOR_SIZE and abs(q[0] - q[4]) < 1e-9 and abs(self.hole_width(e, d, q) - DOOR_SIZE[prev][0]) < 1e-4:
                        tag = prev                          # 已经改成固定尺寸的门(比原来宽，按宽度判会认不出)：沿用原标签
                    if tag and self.vehicle_hole(e, d, q):
                        tag = None                          # 车行出入口：只是洞
                    counts[tag] += 1
                    if tag:
                        q = list(q[:2]) + [1, -DOOR_HEIGHT] + list(q[4:])   # 装门的洞只开到3米高(从天花板往下量：层高-0.3)，上面是墙
                    if tag in DOOR_SIZE:
                        q, ok = self.resize_door(e, d, q, DOOR_SIZE[tag], [o for o in others if o is not orig])
                        counts["门尺寸:" + ("改" if ok else "放不下")] += 1
                        if not ok:
                            print("  门洞放不下%s: %s %s 方向%d %s" % (tag, self.family["prefix"], e.label, d, orig))
                    if runs and runs[-1][0] == tag:
                        runs[-1][1].append(q)
                    else:
                        runs.append((tag, [q]))
                for tag, positions in runs:
                    fresh = {k: v for k, v in entry.items() if k not in ("tag", "positions")}
                    if tag:
                        fresh["tag"] = tag
                    fresh["positions"] = positions
                    entries.append(fresh)
            if entries:
                e.data["doors"] = entries
        return counts

    # ---------------------------------------------------------- 窗
    def window_tag(self, e, d, q, width):
        """这个窗洞装什么窗(标签，对应 Source/Basic/map/window_style.h)；None=只是洞。规则见README.md"窗"。"""
        if e.outdoor or e.space in ("roof", "terrace", "open", "yard", "stall", "garage"):
            return None                                     # 露台、屋顶女儿墙上的缺口不是窗
        if abs(q[2]) < 1e-6 and abs(q[3]) < 1e-6 and not (abs(q[6] - 1) < 1e-6 and abs(q[7]) < 1e-6):
            return None                                     # 只有下沿(顶到天花板)：是围栏式开口(商场走廊朝中庭、车站二楼大厅、外廊)，不装窗
        if abs(q[6] - 1) < 1e-6 and abs(q[7]) < 1e-6 and self.inner_side(e, d, q):
            return None                                     # 开到地面、另一侧是室内：是通道(比如车站走廊通售票厅)，不装玻璃
        prefix = self.family["prefix"]
        full = abs(q[2]) < 1e-6 and abs(q[3]) < 1e-6 and abs(q[6] - 1) < 1e-6 and abs(q[7]) < 1e-6
        public = e.key == "corridors" or e.space in ("lobby", "stair")
        if prefix.startswith("preset_station_"):
            return "station" if public or e.space == "market" else "factory"
        if prefix.startswith(("preset_farm_", "preset_storage_", "preset_factory_", "preset_burger_")):
            return "factory"
        if prefix.startswith("preset_commerce_"):
            return "corridor" if public else "shop"
        if prefix.startswith(("preset_office_", "preset_common_")):
            if public:
                return "corridor"
            return "office" if width >= 3.0 else "small"
        if full:
            return "french"                                 # 住宅里落地的洞：落地推拉门
        if e.space == "balcony":
            return "balcony"
        if public:
            return "corridor" if width >= 3.5 else "small"
        return "sliding" if width >= 2.6 else "small"

    def widen_window(self, e, d, q, others):
        """住宅里手搭的 2 米小窗放大：宽取墙长的 45%(2~3 米)，两侧至少留 0.8 米墙，不碰同一面墙上别的洞；窗顶抬到离天花板 0.4 米。
        窗台高度不动(家具按它避让)。放不下就原样返回。"""
        q = list(q)
        if tuple(q[2:4]) == (0, 0.1):
            q[2:4] = [0, WINDOW_TOP]
        spans, walls = [], []
        for size in self.sizes:
            r = self.rects[size][e.label]
            lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
            spans.append((lo + q[0] * (hi - lo) + q[1], lo + q[4] * (hi - lo) + q[5], lo, hi))
            walls.append(hi - lo)
        if any(abs(abs(b - a) - 0.2) > 1e-4 for a, b, lo, hi in spans):
            return q                                        # 只动 2 米宽的
        want = min(0.3, max(0.2, round(min(walls) * 0.45, 2)))
        grow = (want - 0.2) / 2
        if grow < 0.005:
            return q
        sign = 1 if spans[0][1] > spans[0][0] else -1
        wide = q[:1] + [round(q[1] - sign * grow, 4)] + q[2:5] + [round(q[5] + sign * grow, 4)] + q[6:]
        for i, size in enumerate(self.sizes):
            r = self.rects[size][e.label]
            lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
            a, b = sorted((lo + wide[0] * (hi - lo) + wide[1], lo + wide[4] * (hi - lo) + wide[5]))
            if a < lo + 0.08 - 1e-6 or b > hi - 0.08 + 1e-6:
                return q
            for o in others:
                oa, ob = sorted((lo + o[0] * (hi - lo) + o[1], lo + o[4] * (hi - lo) + o[5]))
                if a < ob + 0.05 and oa < b + 0.05:
                    return q
        return wide

    def tag_windows(self):
        counts = Counter()
        resident = self.family["prefix"].startswith("preset_residence_")
        for e in self.elements:
            entries = []
            for entry in e.data.get("windows", []):
                d = entry["direction"]
                runs = []
                for i, q in enumerate(entry["positions"]):
                    if resident and not e.outdoor and e.space != "balcony":
                        others = [o for w in list(e.data.get("windows", [])) + list(e.data.get("doors", [])) if w.get("direction") == d for o in w["positions"] if o is not q]
                        q = self.widen_window(e, d, q, others)
                    size = self.sizes[0]
                    r = self.rects[size][e.label]
                    lo, hi = (r[1], r[3]) if d < 2 else (r[0], r[2])
                    width = abs((q[4] - q[0]) * (hi - lo) + q[5] - q[1]) * 10.0
                    tag = self.window_tag(e, d, q, width)
                    counts[tag] += 1
                    if runs and runs[-1][0] == tag:
                        runs[-1][1].append(q)
                    else:
                        runs.append((tag, [q]))
                for tag, positions in runs:
                    fresh = {k: v for k, v in entry.items() if k not in ("tag", "positions")}
                    if tag:
                        fresh["tag"] = tag
                    fresh["positions"] = positions
                    entries.append(fresh)
            if entries:
                e.data["windows"] = entries
        return counts

    # ---------------------------------------------------------- 墙
    def tag_walls(self):
        for e in self.elements:
            tags = {}
            for d in e.walls:
                seen = Counter()                             # (情形, 甲, 乙, 看得见) -> 采样点数
                for size in self.sizes:
                    for pin, pout in self.wall_points(size, e, d):
                        o = self.at(size, *pout, skip=e)
                        bare = o is None or OPPOSITE[d] not in o.walls       # 那边没有自己的墙，这一面看得见
                        out_open, in_open = self.is_open(o), e.outdoor
                        if in_open and out_open:
                            s = self.structure(size, *pin, owner=e.label) or self.structure(size, *pout, owner=e.label)
                            seen[("parapet", s, s, bare)] += 1
                        elif out_open:
                            seen[("outer", e.space, self.structure(size, *pin), bare)] += 1
                        elif in_open:
                            seen[("court", self.structure(size, *pout), o.space, bare)] += 1
                        else:
                            seen[("inner", e.space, o.space, bare)] += 1
                where = "%s %s墙%d" % (self.name, e.label, d)
                shown = {k: n for k, n in seen.items() if k[3]}
                hidden = not shown                           # 全被邻居自己的墙挡住，怎么打都行，不用报问题
                shown = shown or seen
                if not shown:
                    continue                                 # 整面都是敞开的
                kinds = Counter()
                for (kind, a, b, _), n in shown.items():
                    kinds[(kind, a, b)] += n
                kind, a, b = sorted(kinds, key=lambda k: ((k[0] == "inner"), -kinds[k]))[0]
                outs = {k[1] if k[0] in ("court", "parapet") else k[2] for k in kinds if k[0] != "inner"}
                if hidden:
                    outs = set()
                if None in outs:
                    self.problems.append("%s 找不到结构" % where)
                if len(outs) > 1:
                    self.problems.append("%s 跨了几个结构 %s" % (where, sorted(map(str, outs))))
                if not hidden and not self.underground and kind != "inner" and any(k[0] == "inner" for k in kinds):
                    self.problems.append("%s 一段朝外、一段朝屋里且那边没有自己的墙 %s" % (where, sorted(k[2] for k in kinds if k[0] == "inner")))
                faces = {}
                inner, outer = SIDES[OPPOSITE[d]], SIDES[d]
                if hidden and kind == "inner":              # 隔墙：对面那一面被邻居自己的墙挡着
                    faces = {s: "inside_" + a for s in SIDES}
                elif kind == "inner":
                    faces = {s: "inside_" + a for s in SIDES}
                    faces[outer] = "inside_" + b
                elif kind == "outer":
                    faces = {s: "outside_%s" % b for s in SIDES}
                    faces[inner] = "inside_" + a
                elif kind == "court":                        # 这堵墙属于室外元素，朝里的面露在室外，朝外的面在邻居屋里
                    faces = {s: "outside_%s" % a for s in SIDES}
                    faces[outer] = "inside_" + b
                else:
                    faces = {s: "outside_%s" % a for s in SIDES}
                    if self.is_parapet(e, d):
                        faces["up"] = "coping"
                tags[str(d)] = faces
            if tags:
                fresh = {}
                done = False
                for k, v in e.data.items():                  # 放在walls/direction后面，保持字段顺序
                    if k == "wallTags":
                        continue
                    if k in ("doors", "windows") and not done:
                        fresh["wallTags"], done = tags, True
                    fresh[k] = v
                if not done:
                    fresh["wallTags"] = tags
                e.data.clear()
                e.data.update(fresh)

    # ---------------------------------------------------------- 板
    def pos(self, axis, edge):
        return tuple(edge[0] * size[axis] + edge[1] for size in self.sizes)

    def span(self, rect):
        """各尺寸下的 (x0,y0,x1,y1)。"""
        return [solve(rect, *size) for size in self.sizes]

    def region_tags(self, rect, old, floor):
        """这块板上出现的全部标签：按第一个尺寸里和它相交的元素的边分格，每格取样。"""
        size = self.sizes[0]
        x0, y0, x1, y1 = solve(rect, *size)
        xs, ys = [x0, x1], [y0, y1]
        for label in self.overlapping(rect):
            r = self.rects[size][label]
            xs += [v for v in (r[0], r[2]) if x0 + 1e-3 < v < x1 - 1e-3]
            ys += [v for v in (r[1], r[3]) if y0 + 1e-3 < v < y1 - 1e-3]
        xs, ys = sorted(xs), sorted(ys)
        bag = Counter()
        for a, b in zip(xs, xs[1:]):
            for c, d in zip(ys, ys[1:]):
                if (b - a) > 2e-3 and (d - c) > 2e-3:
                    bag[self.slab_tag(size, (a + b) / 2, (c + d) / 2, old, floor)] += (b - a) * (d - c)
        return bag

    def overlapping(self, rect):
        spans, found = self.span(rect), []
        for e in self.elements:
            if any(min(s[2], r[2]) - max(s[0], r[0]) > 1e-3 and min(s[3], r[3]) - max(s[1], r[1]) > 1e-3
                   for s, r in ((spans[k], self.rects[size][e.label]) for k, size in enumerate(self.sizes))):
                found.append(e.label)
        return found

    def split(self, rect, old, floor, where):
        """把一块板切成每块只有一种标签的矩形。切线只用相交元素的边，且在所有尺寸下都要落在板里面。"""
        bag = self.region_tags(rect, old, floor)
        if len(bag) <= 1:
            return [(rect, next(iter(bag), None))]
        labels = self.overlapping(rect)
        best = None
        for axis in (0, 1):
            i = 0 if axis == 0 else 2
            lo, hi = self.pos(axis, rect[i:i + 2]), self.pos(axis, rect[i + 4:i + 6])
            edges = {tuple(self.by_label[l].data["rect"][k:k + 2]) for l in labels for k in (i, i + 4)}
            for edge in sorted(edges):
                p = self.pos(axis, edge)
                if not all(a + 1e-3 < v < b - 1e-3 for a, v, b in zip(lo, p, hi)):
                    continue
                one, two = list(rect), list(rect)
                one[i + 4:i + 6], two[i:i + 2] = edge, edge
                pure = sum(max(b.values()) for b in (self.region_tags(one, old, floor), self.region_tags(two, old, floor)))
                cut = sum(1 for l in labels if all(self.rects[size][l][axis] + 1e-3 < v < self.rects[size][l][axis + 2] - 1e-3 for size, v in zip(self.sizes, p)))
                score = (pure, -cut)
                if best is None or score > best[0]:
                    best = (score, one, two)
        if best is None:
            self.problems.append("%s 切不开 %s" % (where, sorted(map(str, bag))))
            return [(rect, bag.most_common(1)[0][0])]
        return self.split(best[1], old, floor, where) + self.split(best[2], old, floor, where)

    @staticmethod
    def merge(pieces):
        """同标签、共一整条边的两块并回一块。"""
        changed = True
        while changed:
            changed = False
            for a in range(len(pieces)):
                for b in range(len(pieces)):
                    if a == b or pieces[a][1] != pieces[b][1]:
                        continue
                    p, q = pieces[a][0], pieces[b][0]
                    for i in (0, 2):
                        o = 2 - i
                        if p[o:o + 2] == q[o:o + 2] and p[o + 4:o + 6] == q[o + 4:o + 6] and p[i + 4:i + 6] == q[i:i + 2]:
                            p[i + 4:i + 6] = q[i + 4:i + 6]
                            del pieces[b]
                            changed = True
                            break
                    if changed:
                        break
                if changed:
                    break
        return pieces

    def slab_tag(self, size, x, y, old, floor):
        e = self.at(size, x, y)
        if floor:
            if e is None or self.is_open(e):
                fixed = OPEN_SPACES.get(e.space) if e is not None else None
                s = self.structure(size, x, y)
                if s in ("frame", "column", "pillar"):      # 方框梁、柱子的顶面
                    return "outside_" + s
                keep = old if old in ("pavement", "driveway", "yard", "terrace", "pier", "roof") else None
                if not self.ground and not self.underground and keep in (None, "pavement"):
                    keep = "terrace"                        # 楼上的露天通道、阳台
                return fixed or keep or self.family.get("open_floor", {}).get(self.suffix, "pavement")
            return "floor_" + e.space
        if e is None or self.is_open(e):
            return "soffit"
        return "ceiling_" + e.space

    def tag_slabs(self, key):
        floor = key == "grounds"
        result = []
        for n, item in enumerate(self.data.get(key, [])):
            rect = list(item["rect"] if isinstance(item, dict) else item)
            for i in (0, 2):                                 # 个别模板的两个角写反了
                if self.pos(i // 2, rect[i:i + 2]) > self.pos(i // 2, rect[i + 4:i + 6]):
                    rect[i:i + 2], rect[i + 4:i + 6] = rect[i + 4:i + 6], rect[i:i + 2]
            old = slab_faces(item).get("up", "")
            for piece, tag in self.merge(self.split(rect, old, floor, "%s %s%d" % (self.name, key, n))):
                result.append(slab_item(piece, self.slab_faces_for(self.sizes[0], solve(piece, *self.sizes[0]), tag, floor)))
        if result:
            self.data[key] = result

    # 墙和楼板大多六面只看得见一两面。看不见的面跟着看得见的那面走，六面就相同了，引擎能用单材质方块，合批数少得多。
    def covers(self, key):
        """这层地板(或天花板)在第一个尺寸下的矩形。"""
        return [solve(x["rect"] if isinstance(x, dict) else x, *self.sizes[0]) for x in self.data.get(key, [])]

    def exposed(self, r, floor):
        """地板的底面(天花板的顶面)会不会被看见：下(上)一层的模板在那里没有天花板(地板)盖着。叠放关系见structures.py的below。"""
        below = self.family.get("below", {})
        names = below.get(self.suffix, []) if floor else [k for k, v in below.items() if self.suffix in v]
        if not names:
            return not floor and not self.underground       # 没有上一层：天花板的顶面就是屋面；没有下一层：地板底下是地
        for name in names:
            other = neighbour(self.family, name)
            sheets = other.covers("ceilings" if floor else "grounds")
            for i in range(7):
                for j in range(7):
                    x, y = r[0] + (r[2] - r[0]) * (i + 0.5) / 7, r[1] + (r[3] - r[1]) * (j + 0.5) / 7
                    if not any(q[0] - 1e-4 <= x <= q[2] + 1e-4 and q[1] - 1e-4 <= y <= q[3] + 1e-4 for q in sheets):
                        e = other.at(self.sizes[0], x, y)
                        if e is None or e.key not in ("stairs", "elevators"):
                            return True
        return False

    def slab_faces_for(self, size, r, tag, floor):
        faces = {side: tag for side in SIDES}
        if self.exposed(r, floor):
            faces["down" if floor else "up"] = "soffit" if floor else "roof"
        for d in range(4):
            seen = None
            for k in range(9):
                t = (k + 0.5) / 9
                x = {0: r[0], 1: r[2]}.get(d, r[0] + (r[2] - r[0]) * t)
                y = {2: r[1], 3: r[3]}.get(d, r[1] + (r[3] - r[1]) * t)
                dx, dy = ((-1, 0), (1, 0), (0, -1), (0, 1))[d]
                e, o = self.at(size, x - dx * PROBE, y - dy * PROBE), self.at(size, x + dx * PROBE, y + dy * PROBE)
                if o is None and (e is None or d not in e.walls):      # 边上没有墙挡着
                    seen = self.structure(size, x - dx * PROBE, y - dy * PROBE) or seen
            if seen is None or self.garage or floor and self.ground and not tag.startswith(("floor", "outside")):
                continue                                     # 一楼的室外铺地，侧边就是铺地自己
            faces[SIDES[d]] = "outside_%s" % (seen if floor else self.family.get("fascia", seen))
        return faces

    def run(self):
        self.door_counts = self.tag_doors()
        self.window_counts = self.tag_windows()
        self.carve_parapets()
        self.close_shafts()
        self.check_voids()
        self.tag_walls()
        self.tag_slabs("grounds")
        self.tag_slabs("ceilings")
        return self.problems


@functools.lru_cache(maxsize=None)
def cached(prefix, suffix):
    family = next(f for f in families() if f["prefix"] == prefix)
    return Template(prefix + suffix, family)


def neighbour(family, suffix):
    """上下相邻层的模板(只读它原来的几何，标签不影响)。"""
    return cached(family["prefix"], suffix)


def save(path, text):
    """内容没变就不写；文件偶尔被杀毒/索引服务占着，占用时等一会儿再试。"""
    with open(path, "rb") as f:
        if f.read() == text.encode("utf-8"):
            return
    for attempt in range(20):
        try:
            with open(path, "wb") as f:
                f.write(text.encode("utf-8"))
            return
        except OSError:
            if attempt == 19:
                raise
            time.sleep(0.5)


def families():
    import structures
    return structures.FAMILIES


def main():
    write = "--write" in sys.argv
    wanted = [a for a in sys.argv[1:] if not a.startswith("--")]
    total, tags = Counter(), {}
    for family in families():
        names = sorted(f[:-7] for f in os.listdir(LAYOUTS) if f.endswith(".layout") and f.startswith(family["prefix"]) and f[len(family["prefix"]):-7] not in family.get("skip", ())
                       and not any(f.startswith(p) for p in family.get("not", ())))
        for name in names:
            if wanted and not any(name.startswith(w) or name.startswith("preset_" + w) for w in wanted):
                continue
            t = Template(name, family)
            before = {k: len(t.data.get(k, [])) for k in ("grounds", "ceilings")}
            for p in t.run():
                print("!!", p)
                total["problems"] += 1
            out = [e.label for e in t.elements if e.outdoor]
            print("%s  露天=%s  %s  地板%d->%d 天花板%d->%d" % (name, ",".join(out), " ".join(t.notes), before["grounds"], len(t.data.get("grounds", [])), before["ceilings"], len(t.data.get("ceilings", []))))
            bag = tags.setdefault(family["prefix"], set())
            for e in t.elements:
                for faces in e.data.get("wallTags", {}).values():
                    bag.update(faces.values())
            for k in ("grounds", "ceilings"):
                for item in t.data.get(k, []):
                    bag.update(slab_faces(item).values())
            total["files"] += 1
            for tag, n in t.door_counts.items():
                total["门:%s" % tag] += n
            for tag, n in t.window_counts.items():
                total["窗:%s" % tag] += n
            if write:
                save(t.path, dump(t.data))
    for prefix, bag in tags.items():
        print("标签 %s: %s" % (prefix, " ".join(sorted(bag))))
    print(dict(total))


if __name__ == "__main__":
    main()
