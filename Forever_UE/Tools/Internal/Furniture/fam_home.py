# 住宅家具(公寓room_flat、别墅都用)。占地尺寸是布局代码写死过的，用dims锁住；高度给None=按做出来的(桌上可以摆东西)。
# 坐标约定见flib.py：+X正面、-X靠墙、原点底面中心。
import math

from flib import asset


# ------------------------------------------------------------------ 摆在台面上的小东西(别的家族也用)
def book_stack(a, x, y, z, n=3, rot=0.0):
    """平放的几本书。"""
    for i in range(n):
        w, d, h = a.rnd.uniform(0.15, 0.19), a.rnd.uniform(0.21, 0.26), a.rnd.uniform(0.018, 0.034)
        with a.at((x, y, z), (0, 0, rot + a.rnd.uniform(-14, 14))):
            a.box((0, 0, h / 2), (w - 0.006, d - 0.006, h - 0.006), "Wax", bevel=0.001, seg=1)
            for s in (0.0015, h - 0.0015):
                a.box((0, 0, s), (w, d, 0.003), "LacNavy" if i % 3 == 0 else "LacRed" if i % 3 == 1 else "LacCream", bevel=0.001, seg=1)
            a.picture("Books/cover%d" % a.rnd.randrange(8), (0, 0, h + 0.0006), d * 0.98, w * 0.98, face="+z", mat="PrintBooks")
            a.box((-w / 2 + 0.001, 0, h / 2), (0.003, d, h), "LacNavy" if i % 3 == 0 else "LacRed" if i % 3 == 1 else "LacCream", bevel=0.001, seg=1)
        z += h + 0.001


def mug(a, x, y, z, mat="Ceramic", r=0.038, h=0.09):
    a.lathe([(0, 0), (r * 0.82, 0), (r, 0.008), (r, h), (r - 0.004, h), (r - 0.005, 0.012), (0, 0.010)], mat, seg=24, center=(x, y, z))
    a.tube([(x, y + r - 0.002, z + h * 0.8), (x, y + r + 0.024, z + h * 0.78), (x, y + r + 0.024, z + h * 0.28), (x, y + r - 0.002, z + h * 0.22)], 0.004, mat, seg=8, fillet=0.016)


def vase(a, x, y, z, mat="Ceramic", h=0.24, flowers=7, flower="FlowerPink"):
    a.lathe([(0, 0), (0.038, 0), (0.058, h * 0.25), (0.062, h * 0.45), (0.034, h * 0.82), (0.040, h), (0.035, h), (0.030, h * 0.82), (0, h * 0.5)], mat, seg=28, center=(x, y, z), smooth=70)
    for i in range(flowers):
        t = 2 * math.pi * i / max(1, flowers) + a.rnd.uniform(-0.3, 0.3)
        r = a.rnd.uniform(0.05, 0.13)
        top = (x + r * math.cos(t), y + r * math.sin(t), z + h + a.rnd.uniform(0.10, 0.22))
        a.tube([(x, y, z + h * 0.6), (x + r * 0.35 * math.cos(t), y + r * 0.35 * math.sin(t), z + h + 0.04), top], 0.0022, "Leaf", seg=5, fillet=0.03, caps=False)
        for k in range(8):
            p = k * math.pi / 4
            a.leaf(top, (math.cos(p), math.sin(p), 0.55), 0.034, 0.020, flower, droop=0.5, seg=3)
        a.sphere((top[0], top[1], top[2] + 0.004), 0.008, "FlowerYellow", seg=8)
        a.leaf((x + r * 0.3 * math.cos(t), y + r * 0.3 * math.sin(t), z + h + 0.03), (math.cos(t + 0.8), math.sin(t + 0.8), 0.6), 0.09, 0.03, "LeafDark", seg=4)


def bowl(a, x, y, z, mat="Ceramic", r=0.13, h=0.07, fruit=True):
    a.lathe([(0, 0), (r * 0.4, 0), (r * 0.45, 0.008), (r * 0.85, h * 0.55), (r, h), (r - 0.005, h), (r * 0.8, h * 0.5), (0, 0.014)], mat, seg=32, center=(x, y, z), smooth=70)
    if fruit:
        for i in range(7):
            t, q = i * 2.4, r * 0.55 * math.sqrt(i / 7.0)
            m = a.rnd.choice(["FruitOrange", "FruitApple", "FruitGreen"])
            a.sphere((x + q * math.cos(t), y + q * math.sin(t), z + h * 0.75 + 0.03 * (1 - i / 7.0)), 0.036, m, seg=16, scale=(1, 1, 0.92))


def table_lamp(a, x, y, z, base="Ceramic", shade="LampShade", h=0.42):
    a.lathe([(0, 0), (0.055, 0), (0.055, 0.012), (0.022, 0.03), (0.048, h * 0.22), (0.05, h * 0.32), (0.018, h * 0.48), (0.012, h * 0.55), (0, h * 0.55)], base, seg=28, center=(x, y, z), smooth=70)
    a.rod((x, y, z + h * 0.5), (x, y, z + h * 0.68), 0.005, "Brass")
    a.lathe([(0.11, h * 0.58), (0.078, h), (0.075, h), (0.107, h * 0.58), (0.11, h * 0.58)], shade, seg=32, center=(x, y, z), smooth=50)


def laptop(a, x, y, z, rot=0.0):
    with a.at((x, y, z), (0, 0, rot)):
        a.box((0, 0, 0.008), (0.22, 0.32, 0.014), "Alu", bevel=0.003)
        a.picture("Signs/keyboard", (-0.02, 0, 0.0155), 0.28, 0.11, face="+z")
        with a.at((-0.108, 0, 0.014), (0, -16, 0)):
            a.box((0, 0, 0.105), (0.008, 0.32, 0.21), "Alu", bevel=0.003)
            a.picture("Screens/desk%d" % a.rnd.randrange(3), (0.0045, 0, 0.107), 0.30, 0.185)


# ------------------------------------------------------------------ 床
@asset("Bed_Double_A", (2.1, 1.8, None), w=1.8, length=2.1, wood="Walnut", head="slat", duvet="CottonNavy", throw="KnitCream", accent=("LinenMustard", "LinenNavy"))
@asset("Bed_Double_B", (2.1, 1.8, None), w=1.8, length=2.1, wood="Oak", head="panel", duvet="CottonWhite", throw="KnitRust", accent=("LinenRust", "LinenBeige"))
@asset("Bed_Double_C", (2.1, 1.5, None), w=1.5, length=2.1, wood="WalnutDark", head="velvet", duvet="CottonCream", throw="KnitTeal", accent=("VelvetTeal", "LinenBeige"))
@asset("Bed_Single_A", (2.0, 1.0, None), w=1.0, length=2.0, wood="Oak", head="slat", duvet="CottonSage", throw="KnitCream", accent=("LinenGreen",))
@asset("Bed_Single_B", (2.0, 1.0, None), w=1.0, length=2.0, wood="Walnut", head="panel", duvet="CottonBlue", throw="KnitNavy", accent=("LinenNavy",))
def bed(a, w, length, wood, head, duvet, throw, accent):
    L, W = length, w - 0.10                                   # 被子垂在床架外侧，总宽=w
    x0, x1 = -L / 2, L / 2
    # 床头：厚0.07，高1.05
    if head == "slat":
        for y in (-W / 2 + 0.03, W / 2 - 0.03):
            a.box((x0 + 0.035, y, 0.525), (0.06, 0.06, 1.05), wood, bevel=0.006, grain="z")
        a.box((x0 + 0.035, 0, 1.015), (0.05, W - 0.06, 0.07), wood, bevel=0.008)
        a.box((x0 + 0.035, 0, 0.50), (0.04, W - 0.06, 0.07), wood, bevel=0.005)
        n = int(W / 0.085)
        for i in range(n):
            a.box((x0 + 0.035, (i + 0.5) / n * (W - 0.14) - (W - 0.14) / 2, 0.76), (0.022, 0.042, 0.46), wood, bevel=0.003, grain="z")
    elif head == "panel":
        a.box((x0 + 0.015, 0, 0.60), (0.03, W, 0.88), wood, bevel=0.006, grain="y")
        n = 2 if w > 1.2 else 1
        for i in range(n):
            a.cushion((x0 + 0.055, ((i + 0.5) / n - 0.5) * (W - 0.06), 0.74), (0.55, (W - 0.06) / n - 0.012, 0.085), "LinenBeige", puff=0.016, round_=0.03, rot=(0, 90, 0), piping="LinenBeige")
    else:
        a.box((x0 + 0.015, 0, 0.56), (0.03, W, 0.96), wood, bevel=0.006, grain="y")
        n = int(W / 0.17)
        for i in range(n):
            a.cushion((x0 + 0.055, ((i + 0.5) / n - 0.5) * W, 0.70), (0.68, W / n - 0.004, 0.085), "VelvetTeal", puff=0.018, round_=0.035, rot=(0, 90, 0), wrinkle=0.002)
    # 床架：侧板、床尾板、腿
    for s in (-1, 1):
        a.box((0.02, s * (W / 2 - 0.0125), 0.25), (L - 0.06, 0.025, 0.16), wood, bevel=0.004)
    a.box((x1 - 0.0135, 0, 0.25), (0.027, W, 0.16), wood, bevel=0.004, grain="y")
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * (L / 2 - 0.10), s * (W / 2 - 0.08), 0), (sx * (L / 2 - 0.10), s * (W / 2 - 0.08), 0.18), 0.018, wood, r2=0.027, seg=16)
    a.box((0.02, 0, 0.215), (L - 0.12, W - 0.06, 0.03), "Plywood", bevel=0.002)
    # 床垫和床笠
    mx0, mx1 = x0 + 0.095, x1 - 0.035
    a.cushion(((mx0 + mx1) / 2, 0, 0.385), (mx1 - mx0, W - 0.055, 0.24), "CottonWhite", puff=0.012, round_=0.05, wrinkle=0.003, piping="CottonGrey", res=0.06)
    # 枕头：两人床两排
    n = 2 if w > 1.2 else 1
    top = 0.505
    for i in range(n):
        y = ((i + 0.5) / n - 0.5) * (W - 0.06)
        pw = (W - 0.08) / n - 0.03
        a.pillow((x0 + 0.275, y, top + 0.165), (0.46, min(0.74, pw), 0.22), "CottonWhite", rot=(0, 52, a.rnd.uniform(-3, 3)))
        a.pillow((x0 + 0.445, y + a.rnd.uniform(-0.02, 0.02), top + 0.150), (0.44, min(0.70, pw - 0.03), 0.21), duvet if duvet != "CottonWhite" else "CottonCream", rot=(0, 50, a.rnd.uniform(-5, 5)))
    for i, m in enumerate(accent):
        a.pillow((x0 + 0.595 + 0.10 * i, (i - (len(accent) - 1) / 2) * 0.30, top + 0.155 + 0.01 * i), (0.38, 0.38 if i else 0.50, 0.17), m, rot=(0, 56, a.rnd.uniform(-8, 8)))
    # 被子：布料模拟，从枕头前盖到床尾，两侧垂下
    col = [(mx0, mx1, -(W - 0.055) / 2, (W - 0.055) / 2, 0.2, 0.505), (x0, x1, -W / 2, W / 2, 0.17, 0.33)]
    dl = L - 0.72
    a.cloth((dl, W + 0.50), (x1 - dl / 2 - 0.02 + 0.06, 0, 0.56), col, duvet, res=0.045, frames=60, thick=0.030, stiff=4, crumple=0.02, seed=len(a.name))
    # 被头翻折的一道
    a.cushion((x1 - dl + 0.14, 0, 0.553), (0.24, W + 0.02, 0.05), "CottonWhite", puff=0.010, round_=0.024, wrinkle=0.010)
    # 床尾搭毯
    a.cloth((0.46, W + 0.36), (x1 - 0.42, 0, 0.64), [(x0 + 0.7, x1 + 0.02, -W / 2 - 0.025, W / 2 + 0.025, 0.1, 0.556)], throw, res=0.035, frames=60, thick=0.014, stiff=1.5, crumple=0.02, seed=3)
    a.hit(x0, x0 + 0.10, -W / 2, W / 2, 0.0, 1.05)
    a.hit(x0 + 0.10, x1, -W / 2, W / 2, 0.0, 0.60)


@asset("Nightstand_A", (0.42, 0.46, None), wood="Oak", front="LacWhite", lamp="Ceramic")
@asset("Nightstand_B", (0.42, 0.46, None), wood="Walnut", front="Walnut", lamp="Brass")
def nightstand(a, wood, front, lamp):
    a.legs(0.155, 0.185, 0.14, wood, r=0.014, splay=0.02)
    a.span(-0.20, 0.185, -0.23, 0.23, 0.14, 0.158, wood, bevel=0.003, grain="y")
    a.span(-0.20, 0.205, -0.23, 0.23, 0.472, 0.49, wood, bevel=0.003, grain="y")
    for s in (-1, 1):
        a.box((-0.005, s * 0.221, 0.315), (0.39, 0.018, 0.32), wood, bevel=0.002, grain="x")
    a.span(-0.20, -0.188, -0.212, 0.212, 0.158, 0.472, wood, bevel=0.001, grain="y")
    a.span(-0.19, 0.17, -0.212, 0.212, 0.30, 0.312, wood, bevel=0.002, grain="y")
    a.span(-0.17, 0.165, -0.208, 0.208, 0.318, 0.465, "Plywood", bevel=0.002)
    a.door(0.167, -0.212, 0.212, 0.314, 0.471, front, handle="knob", hmat="Brass")
    book_stack(a, 0.0, 0.06, 0.158, 2, 80)
    table_lamp(a, -0.06, -0.09, 0.49, lamp, h=0.40)
    book_stack(a, 0.05, 0.10, 0.49, 2, 20)
    a.hit(-0.20, 0.20, -0.23, 0.23, 0.0, 0.49)


@asset("Wardrobe_A", (0.645, 1.6, 2.1), w=1.6, body="Oak", door="LacCream", style="shaker", mirror=False)
@asset("Wardrobe_B", (0.645, 2.0, 2.1), w=2.0, body="OakPale", door="LacWhite", style="flat", mirror=True)
@asset("Wardrobe_C", (0.645, 1.2, 2.1), w=1.2, body="WalnutDark", door="Walnut", style="slat", mirror=False)
def wardrobe(a, w, body, door, style, mirror):
    d0, d1 = -0.3225, 0.255
    a.span(d0 + 0.02, d1 - 0.03, -w / 2 + 0.02, w / 2 - 0.02, 0, 0.07, body, bevel=0.002)                 # 踢脚内收
    for s in (-1, 1):
        a.box(((d0 + d1) / 2, s * (w / 2 - 0.011), 1.06), (d1 - d0, 0.022, 1.98), body, bevel=0.002, grain="z")
    a.span(d0, d1, -w / 2 + 0.022, w / 2 - 0.022, 0.07, 0.092, body, bevel=0.002, grain="y")
    a.span(d0, d0 + 0.012, -w / 2 + 0.022, w / 2 - 0.022, 0.092, 2.05, body, bevel=0.001, grain="z")
    a.span(d0, d1 + 0.034, -w / 2, w / 2, 2.05, 2.10, body, bevel=0.006, grain="y")                      # 顶线
    n = 4 if w >= 1.6 else 2
    if mirror:
        n = 3
    dw = (w - 0.006) / n
    for i in range(n):
        y0 = -w / 2 + 0.003 + i * dw
        if mirror and i == 1:
            a.door(d1 + 0.001, y0, y0 + dw, 0.075, 2.046, door, thick=0.020)
            a.span(d1 + 0.021, d1 + 0.026, y0 + 0.03, y0 + dw - 0.03, 0.12, 2.0, "Mirror", bevel=0.002)
        else:
            z = 0.52 if style == "shaker" and n == 4 else 0.075
            if z > 0.1:
                a.door(d1 + 0.001, y0, y0 + dw, 0.075, 0.296, door, thick=0.020, style="flat", handle="bar", hmat="Brass")
                a.door(d1 + 0.001, y0, y0 + dw, 0.298, 0.518, door, thick=0.020, style="flat", handle="bar", hmat="Brass")
            a.door(d1 + 0.001, y0, y0 + dw, z, 2.046, door, thick=0.020, style=style, handle="bar", side=1 if i % 2 == 0 else -1, hmat="Brass" if style != "flat" else "Steel")


# ------------------------------------------------------------------ 桌椅
def pencil_cup(a, x, y, z):
    a.lathe([(0, 0), (0.034, 0), (0.036, 0.09), (0.033, 0.09), (0.031, 0.006), (0, 0.005)], "LeatherBrown", seg=20, center=(x, y, z))
    for i in range(6):
        t = i * 1.1
        a.rod((x + 0.012 * math.cos(t), y + 0.012 * math.sin(t), z + 0.008), (x + 0.028 * math.cos(t), y + 0.028 * math.sin(t), z + a.rnd.uniform(0.14, 0.17)), 0.0035, a.rnd.choice(["LacYellow", "LacRed", "LacNavy", "LacGreen"]), seg=6)


def desk_lamp(a, x, y, z, mat="MetalBlack", rot=0):
    with a.at((x, y, z), (0, 0, rot)):
        a.cyl((0, 0, 0), (0, 0, 0.018), 0.075, mat, seg=32, bevel=0.005)
        a.rod((0, 0, 0.018), (-0.05, 0, 0.25), 0.006, "Brass")
        a.sphere((-0.05, 0, 0.25), 0.012, mat, seg=12)
        a.rod((-0.05, 0, 0.25), (0.15, 0, 0.40), 0.006, "Brass")
        with a.at((0.17, 0, 0.385), (0, 38, 0)):
            a.lathe([(0.062, -0.06), (0.024, 0.04), (0.0, 0.05)], mat, seg=24, smooth=60)
            a.lathe([(0, 0.02), (0.021, 0.03), (0.058, -0.059)], "LacWhite", seg=24, smooth=60)
            a.sphere((0, 0, -0.02), 0.022, "LightPanel", seg=12)


@asset("Desk_A", (0.6, 1.2, None), w=1.2, top="Oak", leg="MetalBlack", front="LacWhite")
@asset("Desk_B", (0.6, 1.4, None), w=1.4, top="Walnut", leg="MetalDark", front="Walnut")
def desk(a, w, top, leg, front):
    a.span(-0.30, 0.30, -w / 2, w / 2, 0.732, 0.76, top, bevel=0.004, grain="y")
    for s in (-1, 1):                                          # 口字钢架腿
        y = s * (w / 2 - 0.05)
        a.tube([(-0.25, y, 0.015), (0.25, y, 0.015), (0.25, y, 0.715), (-0.25, y, 0.715)], None, leg, closed=True, flat=(0.03, 0.03))
    a.box((-0.23, 0, 0.695), (0.03, w - 0.12, 0.04), leg, bevel=0.003)
    y0, y1 = w / 2 - 0.46, w / 2 - 0.075                       # 活动柜
    a.span(-0.22, 0.21, y0, y1, 0.08, 0.66, front, bevel=0.003)
    for k in range(3):
        a.door(0.211, y0, y1, 0.085 + k * 0.19, 0.275 + k * 0.19, front, handle="lip", hmat="MetalBlack")
    for sx in (-1, 1):
        for y in (y0 + 0.05, y1 - 0.05):
            a.cyl((sx * 0.17, y - 0.012, 0.028), (sx * 0.17, y + 0.012, 0.028), 0.028, "Rubber", seg=16)
            a.box((sx * 0.17, y, 0.062), (0.03, 0.034, 0.03), "MetalDark", bevel=0.003)
    laptop(a, 0.02, -0.12, 0.76, 4)
    desk_lamp(a, -0.17, -w / 2 + 0.16, 0.76, rot=25)
    book_stack(a, -0.12, w / 2 - 0.20, 0.76, 3, 8)
    pencil_cup(a, -0.20, 0.16, 0.76)
    mug(a, 0.12, 0.17, 0.76, "GlossBlue")
    a.hit(-0.30, 0.30, -w / 2, w / 2, 0.70, 0.76)
    a.hit(-0.22, 0.23, y0, y1, 0.0, 0.70)
    for s in (-1, 1):
        a.hit(-0.27, 0.27, s * (w / 2 - 0.05) - 0.02, s * (w / 2 - 0.05) + 0.02, 0.0, 0.70)


def chair_hits(a, back_top, seat_top, d=0.44, w=0.44):
    a.hit(-d / 2, -d / 2 + 0.05, -w / 2 + 0.01, w / 2 - 0.01, seat_top, back_top)
    a.hit(-d / 2 + 0.01, d / 2, -w / 2 + 0.01, w / 2 - 0.01, 0.0, seat_top)


@asset("Chair_A", (0.44, 0.44, 0.92), seat="LinenTeal", wood="Walnut")
def chair_a(a, seat, wood):
    """弯木靠背椅，软坐垫。"""
    for s in (-1, 1):
        a.tube([(0.19, s * 0.185, 0), (0.175, s * 0.18, 0.43)], 0.015, wood, seg=14)
        a.tube([(-0.215, s * 0.19, 0), (-0.165, s * 0.18, 0.40), (-0.165, s * 0.18, 0.55), (-0.205, s * 0.175, 0.90)], 0.015, wood, seg=14, fillet=0.15)
        a.tube([(-0.17, s * 0.182, 0.22), (0.18, s * 0.182, 0.22)], 0.010, wood, seg=10)
    a.tube([(0.18, -0.18, 0.40), (0.18, 0.18, 0.40), (-0.165, 0.18, 0.40), (-0.165, -0.18, 0.40)], None, wood, closed=True, flat=(0.02, 0.055))
    a.cushion((0.005, 0, 0.45), (0.42, 0.43, 0.075), seat, puff=0.022, round_=0.035, piping=seat, dent=0.008)
    for z, h in ((0.865, 0.07), (0.72, 0.045), (0.61, 0.045)):  # 弧形靠背横条
        x = -0.165 - (z - 0.55) * 0.115
        a.tube([(x, -0.178, z), (x - 0.022, -0.09, z), (x - 0.028, 0, z), (x - 0.022, 0.09, z), (x, 0.178, z)], None, wood, flat=(0.018, h), fillet=0.12)
    chair_hits(a, 0.92, 0.48)


@asset("Chair_B", (0.44, 0.44, 0.87), wood="Oak", leg="MetalBlack")
def chair_b(a, wood, leg):
    """层压板椅+钢管腿。"""
    for s in (-1, 1):
        a.tube([(0.20, s * 0.205, 0), (0.15, s * 0.14, 0.43), (-0.12, s * 0.14, 0.43), (-0.205, s * 0.205, 0)], 0.0095, leg, seg=12, fillet=0.04)
        for x in (0.20, -0.205):
            a.cyl((x, s * 0.205, 0), (x, s * 0.205, 0.012), 0.013, "Rubber", seg=12)
    a.rod((0.13, -0.14, 0.43), (0.13, 0.14, 0.43), 0.008, leg)
    a.rod((-0.10, -0.14, 0.43), (-0.10, 0.14, 0.43), 0.008, leg)
    prof = [(0.215, 0.428), (0.18, 0.446), (0.05, 0.446), (-0.10, 0.440), (-0.155, 0.455), (-0.178, 0.52), (-0.20, 0.70), (-0.212, 0.87)]
    a.tube([(x, 0, z) for x, z in prof], None, wood, flat=(0.42, 0.013), fillet=0.07)
    chair_hits(a, 0.87, 0.46)


@asset("DiningChair_A", (0.44, 0.44, 0.97), fabric="LinenBeige", wood="Walnut")
@asset("DiningChair_B", (0.44, 0.44, 0.97), fabric="VelvetNavy", wood="WalnutDark")
def dining_chair(a, fabric, wood):
    a.legs(0.165, 0.165, 0.40, wood, r=0.018, taper=0.6, splay=0.02)
    a.box((0, 0, 0.395), (0.38, 0.38, 0.03), wood, bevel=0.006)
    a.cushion((0.015, 0, 0.45), (0.41, 0.44, 0.10), fabric, puff=0.022, round_=0.045, piping=fabric, dent=0.010)
    with a.at((-0.165, 0, 0.46), (0, -7, 0)):
        a.cushion((0, 0, 0.255), (0.51, 0.42, 0.072), fabric, puff=0.020, round_=0.034, rot=(0, 90, 0), piping=fabric)
        for z in (0.17, 0.33):                                 # 拉扣
            for y in (-0.10, 0.10):
                a.sphere((0.036, y, z), 0.010, fabric, seg=10, scale=(0.5, 1, 1))
    chair_hits(a, 0.97, 0.49)


@asset("DiningTable_A", (0.9, 1.5, None), w=1.5, d=0.9, top="Oak", leg="Oak")
@asset("DiningTable_B", (1.0, 1.8, None), w=1.8, d=1.0, top="Marble", leg="MetalBlack")
def dining_table(a, w, d, top, leg):
    stone = top == "Marble"
    if stone:
        a.prism(rounded(d, w, 0.06), 0.025, top, plane="xy", offset=0.7575, bevel=0.006, seg=3, smooth=60)
        a.prism(rounded(d - 0.10, w - 0.10, 0.05), 0.015, "Plywood", plane="xy", offset=0.737, bevel=0.002)
        for s in (-1, 1):                                      # 交叉钢腿
            y = s * (w / 2 - 0.30)
            a.tube([(-d / 2 + 0.12, y, 0.02), (d / 2 - 0.12, y, 0.715)], None, leg, flat=(0.05, 0.02))
            a.tube([(d / 2 - 0.12, y + 0.021, 0.02), (-d / 2 + 0.12, y + 0.021, 0.715)], None, leg, flat=(0.05, 0.02))
            a.box((0, y + 0.01, 0.012), (d - 0.18, 0.07, 0.022), leg, bevel=0.004)
            a.box((0, y + 0.01, 0.722), (d - 0.18, 0.07, 0.014), leg, bevel=0.003)
        a.rod((0, -w / 2 + 0.31, 0.367), (0, w / 2 - 0.29, 0.367), 0.014, leg, seg=14)
    else:
        n = 5
        for i in range(n):                                     # 拼板桌面
            x = -d / 2 + d * (i + 0.5) / n
            a.box((x, 0, 0.754), (d / n - 0.0015, w, 0.032), top, bevel=0.0022, grain="y")
        a.tube([(-d / 2 + 0.09, -w / 2 + 0.09, 0.69), (d / 2 - 0.09, -w / 2 + 0.09, 0.69), (d / 2 - 0.09, w / 2 - 0.09, 0.69), (-d / 2 + 0.09, w / 2 - 0.09, 0.69)], None, leg, closed=True, flat=(0.022, 0.09))
        for sx in (-1, 1):
            for s in (-1, 1):
                a.prism([(-0.035, 0.738), (0.035, 0.738), (0.022, 0.0), (-0.022, 0.0)], 0.06, leg, plane="yz", bevel=0.006, grain="z", loc=(sx * (d / 2 - 0.085), s * (w / 2 - 0.085), 0))
    z = 0.77
    a.cloth((d * 0.36, w * 0.80), (0, 0, z + 0.02), [(-d / 2, d / 2, -w / 2, w / 2, 0.70, z)], "LinenBeige" if stone else "LinenGrey", res=0.05, frames=14, thick=0.003, crumple=0.015, floor=False)
    vase(a, 0, 0.12, z + 0.004, "Ceramic" if stone else "GlossMint", h=0.20, flower="FlowerWhite" if stone else "FlowerPink")
    bowl(a, 0.02, -0.24, z + 0.004, "Walnut" if stone else "Ceramic", r=0.12)
    a.hit(-d / 2, d / 2, -w / 2, w / 2, 0.68, 0.77)
    for s in (-1, 1):
        if stone:
            a.hit(-d / 2 + 0.09, d / 2 - 0.09, s * (w / 2 - 0.30) - 0.02, s * (w / 2 - 0.30) + 0.04, 0, 0.68)
        else:
            for sx in (-1, 1):
                a.hit(sx * (d / 2 - 0.085) - 0.035, sx * (d / 2 - 0.085) + 0.035, s * (w / 2 - 0.085) - 0.035, s * (w / 2 - 0.085) + 0.035, 0, 0.68)


def rounded(w, h, r):
    from flib import rounded_rect
    return rounded_rect(w, h, r)


# ------------------------------------------------------------------ 沙发
@asset("Sofa3_A", (0.9, 2.25, 0.88), seats=3, fabric="TweedTeal", leg="Walnut", accent=("LinenMustard", "LinenBeige"))
@asset("Sofa3_B", (0.9, 2.25, 0.88), seats=3, fabric="TweedGrey", leg="MetalBlack", accent=("LinenNavy", "LinenWhite"))
@asset("Sofa3_C", (0.9, 2.25, 0.88), seats=3, fabric="LeatherTan", leg="MetalBlack", accent=("LinenBeige", "LinenGreen"))
@asset("Sofa2_A", (0.9, 1.6, 0.88), seats=2, fabric="VelvetPlum", leg="Brass", accent=("LinenPink",))
@asset("Sofa2_B", (0.9, 1.6, 0.88), seats=2, fabric="TweedGreen", leg="Walnut", accent=("LinenRust",))
@asset("Armchair_A", (0.9, 0.95, 0.88), seats=1, fabric="VelvetMustard", leg="Walnut", accent=("LinenWhite",))
@asset("Armchair_B", (0.9, 0.95, 0.88), seats=1, fabric="LeatherBrown", leg="Walnut", accent=("LinenBeige",))
def sofa(a, seats, fabric, leg, accent):
    w, d = seats * 0.65 + 0.30, 0.90
    leather = fabric.startswith("Leather")
    pipe = fabric
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * 0.37, s * (w / 2 - 0.09), 0), (sx * 0.355, s * (w / 2 - 0.10), 0.13), 0.013, leg, r2=0.022, seg=16)
    a.cushion((0.0, 0, 0.215), (d - 0.04, w - 0.04, 0.19), fabric, puff=0.004, round_=0.03, wrinkle=0.002, res=0.07)                     # 底座
    with a.at((-d / 2 + 0.105, 0, 0.28), (0, -7, 0)):                                                                                # 靠背架
        a.cushion((0.0, 0, 0.275), (0.57, w - 0.05, 0.19), fabric, puff=0.010, round_=0.06, rot=(0, 90, 0), wrinkle=0.003, res=0.06)
    for s in (-1, 1):                                                                                                               # 扶手
        a.cushion((0.01, s * (w / 2 - 0.082), 0.40), (d - 0.05, 0.164, 0.46), fabric, puff=0.014, round_=0.06, wrinkle=0.003, piping=pipe, res=0.045)
    for i in range(seats):
        y = (i - (seats - 1) / 2) * 0.65
        a.cushion((0.085, y, 0.385), (d - 0.26, 0.655, 0.17), fabric, puff=0.030, round_=0.05, piping=pipe, dent=0.016, wrinkle=0.006 if leather else 0.004, res=0.035)
        with a.at((-0.205, y, 0.44), (0, -15, a.rnd.uniform(-1.5, 1.5))):
            a.cushion((0, 0, 0.205), (0.43, 0.64, 0.19), fabric, puff=0.045, round_=0.06, rot=(0, 90, 0), piping=pipe, wrinkle=0.008, res=0.035)
    for i, m in enumerate(accent):
        s = -1 if i == 0 else 1
        a.pillow((-0.06, s * (w / 2 - 0.34) if seats > 1 else 0.02, 0.655), (0.40, 0.40, 0.14), m, rot=(0, 70, s * 12))
    if seats >= 3:                                                                                                                  # 扶手搭毯
        a.cloth((0.80, 0.42), (0.0, w / 2 - 0.12, 0.75), [(-0.42, 0.44, w / 2 - 0.175, w / 2 + 0.01, 0.1, 0.635), (-0.3, 0.42, -0.2, w / 2 - 0.1, 0.1, 0.48)], "KnitCream", res=0.03, frames=70, thick=0.010, stiff=0.6, crumple=0.02)
    a.hit(-d / 2, -d / 2 + 0.22, -w / 2 + 0.02, w / 2 - 0.02, 0.0, 0.86)
    a.hit(-d / 2 + 0.22, d / 2 - 0.02, -w / 2 + 0.16, w / 2 - 0.16, 0.0, 0.47)
    for s in (-1, 1):
        a.hit(-d / 2 + 0.22, d / 2 - 0.02, s * (w / 2 - 0.08) - 0.08, s * (w / 2 - 0.08) + 0.08, 0.0, 0.63)


@asset("CoffeeTable_A", (0.55, 1.0, None), w=1.0, d=0.55, top="Oak", leg="Oak")
@asset("CoffeeTable_B", (0.6, 1.2, None), w=1.2, d=0.6, top="MarbleDark", leg="Brass")
def coffee_table(a, w, d, top, leg):
    if top == "Oak":
        a.prism(rounded(d, w, 0.08), 0.028, top, plane="xy", offset=0.386, bevel=0.008, seg=3, grain="y", smooth=60)
        a.prism(rounded(d - 0.14, w - 0.14, 0.05), 0.016, top, plane="xy", offset=0.15, bevel=0.004, grain="y", smooth=60)
        a.legs(d / 2 - 0.09, w / 2 - 0.10, 0.374, leg, r=0.020, taper=0.6, splay=0.03)
        book_stack(a, 0.0, 0.18, 0.158, 3, 85)
    else:
        a.prism(rounded(d, w, 0.03), 0.02, top, plane="xy", offset=0.39, bevel=0.003, grain="y", smooth=60)
        for s in (-1, 1):
            y = s * (w / 2 - 0.12)
            a.tube([(-d / 2 + 0.05, y, 0.012), (d / 2 - 0.05, y, 0.012), (d / 2 - 0.05, y, 0.368), (-d / 2 + 0.05, y, 0.368)], None, leg, closed=True, flat=(0.024, 0.024))
        a.box((0, 0, 0.368), (0.02, w - 0.26, 0.02), leg, bevel=0.002)
    z = 0.40
    book_stack(a, 0.05, -w * 0.24, z, 2, 78)
    bowl(a, -0.02, 0.06, z, "Ceramic", r=0.10, h=0.06)
    mug(a, 0.13, w * 0.30, z, "Ceramic")
    mug(a, -0.10, w * 0.33, z, "GlossMint")
    a.hit(-d / 2, d / 2, -w / 2, w / 2, 0.0, 0.40)


@asset("TvStand_A", (0.41, 1.5, None), w=1.5, body="Oak", front="LacWhite")
@asset("TvStand_B", (0.41, 1.8, None), w=1.8, body="Walnut", front="slat")
def tv_stand(a, w, body, front):
    x0, x1 = -0.205, 0.183
    a.legs(0.13, w / 2 - 0.12, 0.12, body, r=0.018, splay=0.02)
    a.span(x0, x1, -w / 2, w / 2, 0.12, 0.142, body, bevel=0.003, grain="y")
    a.span(x0, x1 + 0.018, -w / 2, w / 2, 0.428, 0.45, body, bevel=0.003, grain="y")
    for y in (-w / 2 + 0.011, w / 2 - 0.011, -w / 6, w / 6):
        a.box(((x0 + x1) / 2, y, 0.285), (x1 - x0, 0.022, 0.286), body, bevel=0.002, grain="x")
    a.span(x0, x0 + 0.01, -w / 2 + 0.02, w / 2 - 0.02, 0.142, 0.428, body, bevel=0.001, grain="y")
    for s in (-1, 1):
        y0, y1 = sorted((s * (w / 2 - 0.003), s * (w / 6 + 0.002)))
        a.door(x1 + 0.0005, y0, y1, 0.144, 0.426, body if front == "slat" else front, style="slat" if front == "slat" else "flat", handle="knob", side=-s, hmat="Brass")
    a.span(x0 + 0.02, x1 - 0.02, -w / 6 + 0.011, w / 6 - 0.011, 0.28, 0.292, body, bevel=0.002, grain="y")      # 中格层板+设备
    a.box((0.0, 0, 0.315), (0.24, w / 3 - 0.10, 0.045), "MetalBlack", bevel=0.004)
    a.box((0.1205, 0.05, 0.315), (0.002, 0.10, 0.018), "GlossBlack", bevel=0.0005)
    a.sphere((0.122, -0.10, 0.315), 0.004, "LedGreen", seg=8)
    for i in range(6):
        a.picture("Books/spine%d" % (i * 5 + 3), (0.06, -w / 6 + 0.04 + i * 0.026, 0.21), 0.024, 0.11)
        a.box((0.0, -w / 6 + 0.04 + i * 0.026, 0.21), (0.119, 0.0245, 0.112), "Wax", bevel=0.001, seg=1)
    # 电视(16:9)
    tw = w * 0.66
    th = tw * 0.5625 + 0.02
    for s in (-1, 1):
        a.tube([(0.10, s * tw * 0.32, 0.456), (0.0, s * tw * 0.30, 0.50), (-0.10, s * tw * 0.32, 0.456)], 0.006, "MetalBlack", seg=10, fillet=0.02)
    zc = 0.50 + th / 2
    a.box((-0.004, 0, zc), (0.022, tw, th), "PlasticBlack", bevel=0.004)
    a.box((-0.030, 0, zc - th * 0.12), (0.035, tw * 0.62, th * 0.52), "PlasticBlack", bevel=0.012)
    a.box((0.0075, 0, zc + 0.004), (0.002, tw - 0.012, th - 0.020), "GlossBlack", bevel=0.0005)
    a.hit(x0, x1 + 0.018, -w / 2, w / 2, 0.0, 0.45)
    a.hit(-0.03, 0.02, -tw / 2, tw / 2, 0.45, 0.50 + th)


# ------------------------------------------------------------------ 厨房
@asset("Fridge_A", (0.725, 0.7, 1.8), body="GlossCream", trim="Chrome", retro=True)
@asset("Fridge_B", (0.725, 0.7, 1.8), body="Steel", trim="SteelDark", retro=False)
def fridge(a, body, trim, retro):
    x0 = -0.3625
    a.span(x0, 0.262, -0.35, 0.35, 0.03, 1.80, "MetalGrey" if not retro else body, bevel=0.03 if retro else 0.006, seg=5 if retro else 2)
    a.span(x0 + 0.04, 0.26, -0.33, 0.33, 0.0, 0.05, "PlasticBlack", bevel=0.004)
    if retro:                                                  # 复古：上冷冻下冷藏，大圆角门
        for z0, z1 in ((0.065, 1.16), (1.172, 1.792)):
            a.span(0.268, 0.345, -0.348, 0.348, z0, z1, body, bevel=0.034, seg=6)
            a.span(0.262, 0.270, -0.335, 0.335, z0 + 0.015, z1 - 0.015, "RubberGrey", bevel=0.002)
            z = z1 - 0.26 if z0 < 0.5 else z0 + 0.20
            a.tube([(0.343, -0.27, z - 0.12), (0.375, -0.27, z - 0.10), (0.375, -0.27, z + 0.10), (0.343, -0.27, z + 0.12)], 0.011, trim, seg=14, fillet=0.02)
        a.box((0.347, 0.0, 1.60), (0.004, 0.20, 0.030), trim, bevel=0.0015)
    else:                                                      # 对开门+抽屉
        for y0, y1, z0, z1 in ((-0.349, -0.002, 0.64, 1.795), (0.002, 0.349, 0.64, 1.795), (-0.349, 0.349, 0.345, 0.634), (-0.349, 0.349, 0.05, 0.339)):
            a.span(0.268, 0.335, y0, y1, z0, z1, body, bevel=0.007, seg=3, grain="z")
        a.span(0.262, 0.268, -0.34, 0.34, 0.06, 1.79, "RubberGrey", bevel=0.001)
        for s in (-1, 1):
            a.handle((0.335, s * 0.035, 1.20), 0.80, trim, "z", out=0.027, r=0.0075)
        for z in (0.60, 0.305):
            a.handle((0.335, 0, z), 0.56, trim, "y", out=0.027, r=0.0075)
        a.box((0.336, -0.175, 1.36), (0.003, 0.10, 0.16), "GlossBlack", bevel=0.001)
        a.picture("Screens/clock", (0.3385, -0.175, 1.40), 0.07, 0.035)


def counter_base(a, w, front, style, hmat, doors=2, drawers=True, x0=-0.31, x1=0.245):
    """地柜：内收踢脚、柜体、上抽屉下柜门。"""
    a.span(x0 + 0.02, x1 - 0.045, -w / 2 + 0.005, w / 2 - 0.005, 0.0, 0.10, "LacCharcoal", bevel=0.002)
    a.span(x0, x1, -w / 2, w / 2, 0.10, 0.86, front, bevel=0.002)
    dw = w / doors
    for i in range(doors):
        y0 = -w / 2 + i * dw
        if drawers:
            a.door(x1 + 0.0005, y0, y0 + dw, 0.70, 0.855, front, handle="bar", hmat=hmat, style="flat")
        a.door(x1 + 0.0005, y0, y0 + dw, 0.105, 0.697 if drawers else 0.855, front, handle="bar", hmat=hmat, style=style, side=1 if i % 2 == 0 else -1)


@asset("Counter_A", (0.62, 1.01, None), front="LacCream", top="Quartz", style="shaker", hmat="Brass")
@asset("Counter_B", (0.62, 1.01, None), front="LacBlue", top="QuartzDark", style="flat", hmat="Steel")
def counter(a, front, top, style, hmat):
    counter_base(a, 1.0, front, style, hmat)
    a.span(-0.31, 0.31, -0.505, 0.505, 0.862, 0.90, top, bevel=0.004)
    a.span(-0.31, -0.298, -0.505, 0.505, 0.90, 0.95, top, bevel=0.002)
    if style == "shaker":                                      # 烤面包机+砧板+罐子
        a.box((-0.08, -0.26, 0.99), (0.16, 0.27, 0.17), "GlossCream", bevel=0.03, seg=5)
        for x in (-0.115, -0.045):
            a.box((x, -0.26, 1.0745), (0.028, 0.20, 0.004), "Black", bevel=0.001)
        a.box((0.006, -0.26, 0.96), (0.012, 0.02, 0.03), "Chrome", bevel=0.003)
        for i, (y, h) in enumerate(((0.06, 0.18), (0.18, 0.15), (0.29, 0.12))):
            a.lathe([(0, 0), (0.048, 0), (0.05, 0.006), (0.05, h - 0.01), (0.046, h), (0, h)], "Ceramic", seg=28, center=(-0.17, y, 0.90))
            a.cyl((-0.17, y, 0.90 + h), (-0.17, y, 0.918 + h), 0.047, "Oak", seg=28)
            a.sphere((-0.17, y, 0.928 + h), 0.012, "Oak", seg=12)
        a.prism(rounded(0.24, 0.34, 0.03), 0.018, "Oak", plane="xy", offset=0.91, bevel=0.004, loc=(0.10, 0.20, 0), rot=(0, 0, 8), grain="y")
        a.sphere((0.08, 0.16, 0.955), 0.035, "Tomato", seg=16, scale=(1, 1, 0.85))
        a.sphere((0.14, 0.23, 0.95), 0.030, "Tomato", seg=16, scale=(1, 1, 0.85))
    else:                                                      # 微波炉+刀架
        a.span(-0.27, 0.07, -0.45, 0.03, 0.91, 1.17, "MetalDark", bevel=0.006)
        a.span(0.07, 0.082, -0.445, -0.095, 0.918, 1.162, "GlossBlack", bevel=0.004)
        a.span(0.07, 0.080, -0.092, 0.026, 0.918, 1.162, "PlasticDark", bevel=0.003)
        a.handle((0.082, -0.115, 1.04), 0.18, "Steel", "z", out=0.022, r=0.006)
        a.picture("Screens/clock", (0.0808, -0.033, 1.12), 0.08, 0.035)
        for r in range(4):
            for c in range(3):
                a.box((0.0815, -0.06 + c * 0.027, 0.95 + r * 0.033), (0.004, 0.018, 0.018), "PlasticGrey", bevel=0.002)
        a.box((-0.10, 0.22, 1.02), (0.16, 0.11, 0.23), "Walnut", bevel=0.006, rot=(0, -18, 0))
        for i in range(5):
            a.box((-0.145 + 0.02 * (i % 2), 0.18 + i * 0.021, 1.165), (0.022, 0.012, 0.09), "PlasticBlack", bevel=0.004, rot=(0, -18, 0))
        mug(a, 0.14, 0.34, 0.90, "GlossRed")
        mug(a, 0.02, 0.40, 0.90, "Ceramic")
    a.hit(-0.31, 0.31, -0.5, 0.5, 0.0, 0.90)


@asset("Stove_A", (0.635, 0.62, None), body="GlossCream", trim="Brass")
@asset("Stove_B", (0.635, 0.62, None), body="Steel", trim="Steel")
def stove(a, body, trim):
    x0, x1 = -0.31, 0.27
    a.span(x0, x1, -0.31, 0.31, 0.06, 0.885, body if body != "Steel" else "MetalDark", bevel=0.004)
    a.span(x0 + 0.04, x1 - 0.04, -0.29, 0.29, 0.0, 0.06, "MetalBlack", bevel=0.003)
    a.span(x1, x1 + 0.028, -0.308, 0.308, 0.07, 0.205, body, bevel=0.005, grain="y")                                  # 底抽屉
    a.handle((x1 + 0.028, 0, 0.165), 0.36, trim, "y", out=0.022, r=0.006)
    a.span(x1, x1 + 0.030, -0.308, 0.308, 0.212, 0.745, body, bevel=0.005, grain="y")                                 # 烤箱门
    a.span(x1 + 0.029, x1 + 0.033, -0.23, 0.23, 0.28, 0.61, "GlossBlack", bevel=0.002)
    a.handle((x1 + 0.030, 0, 0.69), 0.50, trim, "y", out=0.034, r=0.009)
    a.span(x1 - 0.02, x1 + 0.022, -0.308, 0.308, 0.755, 0.885, body, bevel=0.006, grain="y")                          # 旋钮面板
    for i in range(5):
        y = -0.23 + i * 0.115
        a.cyl((x1 + 0.022, y, 0.82), (x1 + 0.030, y, 0.82), 0.027, "SteelDark", seg=24)
        a.cyl((x1 + 0.030, y, 0.82), (x1 + 0.054, y, 0.82), 0.020, "MetalBlack", seg=24, bevel=0.004)
        a.box((x1 + 0.0545, y, 0.830), (0.002, 0.004, 0.018), "LacWhite", bevel=0.0005)
    a.span(x0, 0.30, -0.31, 0.31, 0.885, 0.90, "SteelDark" if body == "Steel" else "GlossBlack", bevel=0.004)           # 灶面
    for x, y, r in ((-0.15, -0.155, 0.05), (-0.15, 0.155, 0.038), (0.12, -0.155, 0.038), (0.12, 0.155, 0.055)):
        a.cyl((x, y, 0.90), (x, y, 0.910), r + 0.012, "SteelDark", seg=28)
        a.cyl((x, y, 0.910), (x, y, 0.920), r, "CastIron", seg=28, bevel=0.003)
    for y in (-0.155, 0.155):                                  # 铸铁锅架
        for x in (-0.28, 0.255):
            a.box((x, y, 0.928), (0.012, 0.27, 0.012), "CastIron", bevel=0.002)
        for s in (-0.13, 0.0, 0.13):
            a.box((-0.0125, y + s, 0.931), (0.535, 0.012, 0.014), "CastIron", bevel=0.002)
        for x in (-0.28, 0.255):
            for s in (-0.12, 0.12):
                a.box((x, y + s, 0.912), (0.012, 0.012, 0.022), "CastIron", bevel=0.001)
    a.lathe([(0, 0.0), (0.095, 0.0), (0.105, 0.012), (0.105, 0.13), (0.109, 0.135), (0.101, 0.135), (0.099, 0.02), (0, 0.016)], "GlossRed" if body != "Steel" else "Steel", seg=36, center=(-0.15, -0.155, 0.938))      # 锅
    a.lathe([(0.106, 0.135), (0.09, 0.15), (0.03, 0.163), (0, 0.164)], "GlossRed" if body != "Steel" else "Steel", seg=36, center=(-0.15, -0.155, 0.938), smooth=60)
    a.knob((-0.15, -0.155, 1.10), "MetalBlack", r=0.014, normal="+z")
    for s in (-1, 1):
        a.tube([(-0.18, -0.155 + s * 0.104, 1.045), (-0.18, -0.155 + s * 0.135, 1.045), (-0.12, -0.155 + s * 0.135, 1.045), (-0.12, -0.155 + s * 0.104, 1.045)], 0.006, "MetalBlack", seg=8, fillet=0.015)
    a.hit(-0.31, 0.31, -0.31, 0.31, 0.0, 0.94)


@asset("SinkCounter_A", (0.61, 1.21, None), front="LacCream", top="Quartz", style="shaker", hmat="Brass")
@asset("SinkCounter_B", (0.61, 1.21, None), front="LacBlue", top="QuartzDark", style="flat", hmat="Steel")
def sink_counter(a, front, top, style, hmat):
    counter_base(a, 1.2, front, style, hmat, doors=3, drawers=False, x0=-0.30, x1=0.235)
    x0, x1, y0, y1 = -0.305, 0.305, -0.605, 0.605
    hx0, hx1, hy0, hy1 = -0.16, 0.22, -0.42, 0.14
    for p in ((x0, x1, y0, hy0), (x0, x1, hy1, y1), (x0, hx0, hy0, hy1), (hx1, x1, hy0, hy1)):
        a.span(*p, 0.862, 0.90, top, bevel=0.0012)
    a.span(x0, x0 + 0.012, y0, y1, 0.90, 0.95, top, bevel=0.002)
    t = 0.006                                                   # 不锈钢槽
    a.span(hx0, hx1, hy0, hy1, 0.68, 0.686, "Steel", bevel=0.001)
    for p in ((hx0, hx0 + t, hy0, hy1), (hx1 - t, hx1, hy0, hy1), (hx0, hx1, hy0, hy0 + t), (hx0, hx1, hy1 - t, hy1)):
        a.span(*p, 0.68, 0.899, "Steel", bevel=0.0015)
    a.cyl((0.03, -0.14, 0.686), (0.03, -0.14, 0.690), 0.04, "SteelDark", seg=28)
    a.cyl((-0.23, -0.14, 0.90), (-0.23, -0.14, 0.925), 0.026, "Chrome", seg=24)                                        # 鹅颈龙头
    a.tube([(-0.23, -0.14, 0.92), (-0.23, -0.14, 1.20), (-0.13, -0.14, 1.26), (-0.04, -0.14, 1.20), (-0.04, -0.14, 1.12)], 0.011, "Chrome", seg=16, fillet=0.07)
    a.rod((-0.23, -0.115, 0.95), (-0.21, -0.055, 0.985), 0.006, "Chrome")
    for i in range(7):                                          # 沥水架+盘子
        a.tube([(-0.18, 0.24 + i * 0.045, 0.905), (-0.18, 0.24 + i * 0.045, 1.0), (0.12, 0.24 + i * 0.045, 1.0), (0.12, 0.24 + i * 0.045, 0.905)], 0.0022, "Chrome", seg=6, fillet=0.02)
    a.tube([(-0.20, 0.22, 0.91), (0.14, 0.22, 0.91), (0.14, 0.53, 0.91), (-0.20, 0.53, 0.91)], 0.004, "Chrome", seg=8, closed=True, fillet=0.03)
    for i in range(4):
        with a.at((-0.03, 0.265 + i * 0.045, 1.02), (90 + 8, 0, 0)):
            a.lathe([(0, 0), (0.06, 0.0), (0.105, 0.012), (0.105, 0.016), (0.06, 0.005), (0, 0.005)], "Ceramic", seg=32, smooth=60)
    a.lathe([(0, 0), (0.03, 0), (0.032, 0.01), (0.032, 0.12), (0.012, 0.15), (0.012, 0.17), (0, 0.17)], "GlossGreen", seg=20, center=(-0.23, 0.08, 0.90))
    a.hit(x0, x1, -0.6, 0.6, 0.0, 0.90)


@asset("WallCabinet_A", (0.365, 1.0, 0.7), front="LacCream", style="shaker", hmat="Brass")
@asset("WallCabinet_B", (0.365, 1.0, 0.7), front="LacBlue", style="flat", hmat="Steel")
def wall_cabinet(a, front, style, hmat):
    a.ground = False
    a.wall = True
    a.span(-0.1825, 0.138, -0.5, 0.5, 0.0, 0.70, front, bevel=0.002)
    for i in range(2):
        a.door(0.139, -0.5 + i * 0.5, i * 0.5, 0.0, 0.70, front, style=style, handle="bar", side=1 if i == 0 else -1, hmat=hmat)
    a.box((-0.02, 0, -0.004), (0.03, 0.80, 0.006), "LightPanel", bevel=0.002)


# ------------------------------------------------------------------ 卫浴
def ellipse_loft(a, rings, mat, seg=36, matrix=None):
    """按(中心x, 半长x, 半宽y, z)的椭圆逐层放样；半径为0收口。"""
    import bmesh
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rows = []
    for cx, rx, ry, z in rings:
        if rx < 1e-5:
            rows.append([bm.verts.new((cx, 0, z))])
        else:
            rows.append([bm.verts.new((cx + rx * math.cos(2 * math.pi * k / seg), ry * math.sin(2 * math.pi * k / seg), z)) for k in range(seg)])
    for i in range(len(rows) - 1):
        A, B = rows[i], rows[i + 1]
        for k in range(seg):
            j = (k + 1) % seg
            if len(A) == 1:
                q = [A[0], B[j], B[k]]
            elif len(B) == 1:
                q = [A[k], A[j], B[0]]
            else:
                q = [A[k], A[j], B[j], B[k]]
            f = bm.faces.new(q)
            for l in f.loops:
                l[uv].uv = (l.vert.co.x + l.vert.co.z, l.vert.co.y)
    bm.normal_update()
    a.merge(bm, mat, 50.0, matrix)


@asset("Toilet", (0.69, 0.38, 0.78))
def toilet(a):
    """连体马桶。"""
    ellipse_loft(a, [(0.02, 0.0, 0.0, 0.0), (0.02, 0.22, 0.125, 0.0), (0.02, 0.215, 0.12, 0.02), (0.02, 0.20, 0.11, 0.12), (0.04, 0.225, 0.135, 0.24), (0.06, 0.275, 0.175, 0.35), (0.06, 0.285, 0.185, 0.40),
                     (0.06, 0.275, 0.178, 0.41), (0.06, 0.20, 0.125, 0.405), (0.06, 0.17, 0.10, 0.33), (0.05, 0.08, 0.05, 0.24), (0.05, 0.0, 0.0, 0.235)], "Ceramic")
    a.span(-0.345, -0.10, -0.15, 0.15, 0.0, 0.40, "Ceramic", bevel=0.035, seg=5)
    a.span(-0.345, -0.155, -0.185, 0.185, 0.36, 0.745, "Ceramic", bevel=0.03, seg=5)
    a.span(-0.345, -0.145, -0.19, 0.19, 0.745, 0.78, "Ceramic", bevel=0.012, seg=4)
    a.cyl((-0.25, 0, 0.78), (-0.25, 0, 0.786), 0.028, "Chrome", seg=24)
    ellipse_loft(a, [(0.06, 0.0, 0.0, 0.412), (0.06, 0.27, 0.178, 0.412), (0.06, 0.285, 0.188, 0.418), (0.06, 0.285, 0.188, 0.436), (0.06, 0.27, 0.178, 0.446), (0.06, 0.0, 0.0, 0.450)], "GlossWhite")
    for s in (-1, 1):
        a.cyl((-0.155, s * 0.07 - 0.015, 0.445), (-0.155, s * 0.07 + 0.015, 0.445), 0.012, "Chrome", seg=14)
    a.hit(-0.345, -0.145, -0.19, 0.19, 0.0, 0.78)
    a.hit(-0.145, 0.345, -0.18, 0.18, 0.0, 0.45)


@asset("Washbasin", (0.46, 0.56, None))
def washbasin(a):
    """立柱盆+镜前置物：柱、椭圆盆、龙头。"""
    ellipse_loft(a, [(-0.07, 0.0, 0.0, 0.0), (-0.07, 0.10, 0.10, 0.0), (-0.07, 0.095, 0.095, 0.03), (-0.07, 0.072, 0.075, 0.12), (-0.07, 0.068, 0.07, 0.55), (-0.06, 0.09, 0.10, 0.70)], "Ceramic")
    ellipse_loft(a, [(-0.05, 0.09, 0.10, 0.68), (0.0, 0.19, 0.24, 0.79), (0.0, 0.225, 0.275, 0.845), (0.0, 0.23, 0.28, 0.865), (0.0, 0.222, 0.272, 0.875), (0.015, 0.175, 0.225, 0.872), (0.015, 0.155, 0.20, 0.82),
                     (0.01, 0.09, 0.12, 0.755), (0.01, 0.0, 0.0, 0.75)], "Ceramic", seg=48)
    a.span(-0.23, -0.15, -0.20, 0.20, 0.80, 0.876, "Ceramic", bevel=0.02, seg=4)
    a.cyl((0.01, 0, 0.751), (0.01, 0, 0.755), 0.022, "Chrome", seg=20)
    a.cyl((-0.185, 0, 0.875), (-0.185, 0, 0.95), 0.020, "Chrome", seg=20, bevel=0.005)
    a.tube([(-0.185, 0, 0.93), (-0.10, 0, 0.975), (-0.055, 0, 0.955)], 0.011, "Chrome", seg=14, fillet=0.03)
    a.rod((-0.19, 0, 0.95), (-0.215, 0, 1.0), 0.006, "Chrome")
    a.lathe([(0, 0), (0.026, 0), (0.028, 0.01), (0.028, 0.10), (0.010, 0.12), (0.010, 0.135), (0, 0.135)], "GlossMint", seg=20, center=(-0.19, 0.13, 0.876))
    a.lathe([(0, 0), (0.030, 0), (0.033, 0.09), (0.030, 0.09), (0.027, 0.006), (0, 0.005)], "Ceramic", seg=20, center=(-0.19, -0.13, 0.876))
    for s, m in ((-0.008, "GlossBlue"), (0.010, "GlossRed")):
        a.rod((-0.19 + s, -0.13, 0.885), (-0.19 + s * 2.6, -0.13 + s * 1.6, 1.05), 0.0035, m, seg=6)
        a.box((-0.19 + s * 2.7, -0.13 + s * 1.7, 1.055), (0.010, 0.012, 0.028), "PlasticWhite", bevel=0.003)
    a.hit(-0.23, 0.23, -0.28, 0.28, 0.68, 0.88)
    a.hit_capsule((-0.07, 0, 0.1), (-0.07, 0, 0.62), 0.09)


@asset("Bathtub", (0.76, 1.6, None))
def bathtub(a):
    with a.at((0, 0, 0), (0, 0, 90)):
        ellipse_loft(a, [(0, 0.0, 0.0, 0.06), (0, 0.62, 0.23, 0.06), (0, 0.68, 0.275, 0.10), (0, 0.74, 0.325, 0.32), (0, 0.79, 0.365, 0.52), (0, 0.80, 0.38, 0.555), (0, 0.795, 0.375, 0.575), (0, 0.765, 0.345, 0.575), (0, 0.745, 0.325, 0.55),
                         (0, 0.70, 0.285, 0.32), (0, 0.62, 0.23, 0.16), (0, 0.50, 0.15, 0.135), (0, 0.0, 0.0, 0.130)], "Ceramic", seg=56)
        ellipse_loft(a, [(0, 0.738, 0.318, 0.42), (0, 0.0, 0.0, 0.421)], "Water", seg=56)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.tube([(sx * 0.18, s * 0.50, 0.12), (sx * 0.235, s * 0.55, 0.06), (sx * 0.25, s * 0.565, 0.0)], 0.017, "Chrome", seg=14, fillet=0.03)
            a.sphere((sx * 0.25, s * 0.565, 0.016), 0.026, "Chrome", seg=16, scale=(1, 1, 0.6))
    a.rod((-0.345, -0.08, 0.0), (-0.345, -0.08, 0.72), 0.011, "Chrome", seg=14)                       # 落地龙头
    a.rod((-0.345, 0.08, 0.0), (-0.345, 0.08, 0.72), 0.011, "Chrome", seg=14)
    a.rod((-0.345, -0.12, 0.72), (-0.345, 0.12, 0.72), 0.014, "Chrome", seg=14)
    a.tube([(-0.345, 0, 0.72), (-0.345, 0, 0.80), (-0.22, 0, 0.80), (-0.22, 0, 0.74)], 0.011, "Chrome", seg=14, fillet=0.03)
    for s in (-1, 1):
        a.tube([(-0.345, s * 0.12 - 0.03, 0.765), (-0.345, s * 0.12 + 0.03, 0.765)], 0.005, "Chrome", seg=8)
        a.rod((-0.345, s * 0.12, 0.72), (-0.345, s * 0.12, 0.765), 0.006, "Chrome")
    a.cloth((0.42, 0.62), (0.30, 0.42, 0.68), [(0.18, 0.38, -0.75, 0.75, 0.1, 0.575)], "CottonBlue", res=0.03, frames=60, thick=0.008, stiff=0.6, crumple=0.02)
    a.hit(-0.38, 0.38, -0.80, 0.80, 0.0, 0.575)


@asset("Shower", (0.9, 0.9, 2.06))
def shower(a):
    """方形淋浴房：底盘、两面玻璃、花洒柱。"""
    a.span(-0.45, 0.45, -0.45, 0.45, 0.0, 0.06, "Ceramic", bevel=0.012, seg=3)
    a.span(-0.39, 0.39, -0.39, 0.39, 0.056, 0.062, "GlossWhite", bevel=0.002)
    a.cyl((0, 0, 0.061), (0, 0, 0.066), 0.045, "Chrome", seg=28)
    for s in (-1, 1):                                           # 左右玻璃+铝框；正面敞开，人能走进去
        a.span(-0.44, 0.42, s * 0.435 - 0.004, s * 0.435 + 0.004, 0.07, 1.96, "Glass", bevel=0.001)
        a.span(-0.45, 0.45, s * 0.435 - 0.012, s * 0.435 + 0.012, 0.06, 0.078, "Alu", bevel=0.002)
        a.span(-0.45, 0.45, s * 0.435 - 0.012, s * 0.435 + 0.012, 1.955, 1.975, "Alu", bevel=0.002)
        a.box((0.437, s * 0.435, 1.01), (0.022, 0.028, 1.92), "Alu", bevel=0.003)
        a.box((-0.438, s * 0.435, 1.01), (0.022, 0.028, 1.92), "Alu", bevel=0.003)
    a.rod((-0.40, 0, 0.75), (-0.40, 0, 2.0), 0.011, "Chrome", seg=16)
    a.tube([(-0.40, 0, 1.98), (-0.40, 0, 2.045), (-0.08, 0, 2.045), (-0.08, 0, 2.005)], 0.011, "Chrome", seg=16, fillet=0.05)
    a.cyl((-0.08, 0, 1.985), (-0.08, 0, 2.007), 0.12, "Chrome", seg=40, r2=0.11, bevel=0.004)
    a.cyl((-0.08, 0, 1.982), (-0.08, 0, 1.986), 0.112, "GrilleDark", seg=40)
    a.box((-0.40, 0, 1.0), (0.05, 0.30, 0.045), "Chrome", bevel=0.016, seg=4)
    for s in (-1, 1):
        a.cyl((-0.40, s * 0.15, 1.0), (-0.40, s * 0.19, 1.0), 0.024, "Chrome", seg=20, bevel=0.004)
    a.cyl((-0.37, 0.07, 1.36), (-0.31, 0.07, 1.42), 0.016, "Chrome", r2=0.042, seg=24)                                   # 手持花洒
    a.tube([(-0.37, 0.07, 1.36), (-0.36, 0.09, 1.1), (-0.33, 0.12, 0.75), (-0.37, 0.05, 0.62), (-0.40, 0.02, 0.97)], 0.006, "Chrome", seg=8, fillet=0.12)
    a.box((-0.395, -0.12, 1.25), (0.09, 0.22, 0.012), "Glass", bevel=0.003)
    a.lathe([(0, 0), (0.028, 0), (0.03, 0.01), (0.03, 0.14), (0.012, 0.16), (0, 0.16)], "GlossGreen", seg=18, center=(-0.39, -0.17, 1.256))
    a.lathe([(0, 0), (0.026, 0), (0.028, 0.01), (0.028, 0.12), (0.012, 0.14), (0, 0.14)], "GlossCream", seg=18, center=(-0.39, -0.09, 1.256))
    for s in (-1, 1):
        a.hit(-0.45, 0.45, s * 0.435 - 0.015, s * 0.435 + 0.015, 0.0, 1.98)
    a.hit(-0.45, -0.36, -0.20, 0.20, 0.6, 2.06)


@asset("WashingMachine", (0.615, 0.6, None))
def washing_machine(a):
    a.span(-0.3075, 0.275, -0.30, 0.30, 0.015, 0.85, "GlossWhite", bevel=0.010, seg=3)
    a.legs(0.24, 0.25, 0.02, "Rubber", r=0.022, taper=1.0)
    a.span(0.27, 0.285, -0.298, 0.298, 0.735, 0.845, "GlossWhite", bevel=0.005)
    a.span(0.284, 0.288, -0.285, -0.13, 0.75, 0.83, "PlasticGrey", bevel=0.002)
    a.cyl((0.284, 0.0, 0.79), (0.310, 0.0, 0.79), 0.030, "Chrome", seg=32, bevel=0.004)
    a.picture("Screens/clock", (0.2862, 0.17, 0.79), 0.13, 0.055)
    with a.at((0.27, 0, 0.40), (0, 90, 0)):                        # 圆门
        a.lathe([(0.135, 0.005), (0.145, 0.02), (0.175, 0.030), (0.195, 0.022), (0.205, 0.0)], "Chrome", seg=56, smooth=60)
        a.lathe([(0, -0.02), (0.09, -0.012), (0.138, 0.012), (0.140, 0.008), (0.0, -0.06)], "GlassDark", seg=48, smooth=80)
        a.lathe([(0.0, -0.05), (0.13, -0.05), (0.142, 0.004)], "SteelDark", seg=40, smooth=60)
    a.box((0.302, -0.185, 0.40), (0.014, 0.022, 0.09), "Chrome", bevel=0.005)
    a.box((0.276, 0.20, 0.075), (0.004, 0.12, 0.07), "PlasticGrey", bevel=0.002)
    for i, (m, h) in enumerate((("GlossBlue", 0.24), ("GlossYellow", 0.20))):            # 顶上两瓶洗衣液
        a.lathe([(0, 0), (0.045, 0), (0.05, 0.01), (0.05, h * 0.65), (0.022, h * 0.82), (0.022, h), (0, h)], m, seg=20, center=(-0.18, 0.12 + i * 0.12, 0.85))
    a.hit(-0.30, 0.30, -0.30, 0.30, 0.0, 0.85)


# ------------------------------------------------------------------ 柜、毯、植物、灯
def row_of_books(a, x, y0, y1, z, hmin=0.18, hmax=0.25, depth=0.17, lean=True):
    """一排立着的书，书脊朝+X。x=书脊所在平面。"""
    y = y0
    while y < y1 - 0.02:
        t = a.rnd.uniform(0.018, 0.040)
        h = a.rnd.uniform(hmin, hmax)
        if y + t > y1:
            break
        cy = y + t / 2
        a.box((x - depth / 2 - 0.0008, cy, z + h / 2), (depth, t - 0.006, h - 0.004), "Wax", bevel=0.001, seg=1)
        a.picture("Books/spine%d" % a.rnd.randrange(96), (x, cy, z + h / 2), t - 0.001, h)
        for s in (-1, 1):
            a.box((x - depth / 2, cy + s * (t / 2 - 0.0012), z + h / 2), (depth + 0.002, 0.0016, h + 0.002), a.rnd.choice(["LacNavy", "LacRed", "LacGreen", "LacTaupe", "LacCharcoal", "LacCream"]), bevel=0.0003, seg=1)
        y += t
    return y


@asset("Bookshelf_A", (0.3, 0.9, 1.8), w=0.9, wood="Oak")
@asset("Bookshelf_B", (0.3, 1.2, 1.8), w=1.2, wood="WalnutDark")
def bookshelf(a, w, wood):
    h = 1.8
    for s in (-1, 1):
        a.box((0, s * (w / 2 - 0.0125), h / 2), (0.30, 0.025, h), wood, bevel=0.002, grain="z")
    a.span(-0.15, -0.142, -w / 2 + 0.02, w / 2 - 0.02, 0.06, h - 0.02, wood, bevel=0.0005, grain="z")
    levels = [0.06, 0.40, 0.74, 1.08, 1.42, h - 0.025]
    for z in levels:
        a.span(-0.142, 0.148, -w / 2 + 0.025, w / 2 - 0.025, z, z + 0.025, wood, bevel=0.002, grain="y")
    a.span(-0.142, 0.12, -w / 2 + 0.025, w / 2 - 0.025, 0.0, 0.06, wood, bevel=0.002, grain="y")
    inner0, inner1 = -w / 2 + 0.032, w / 2 - 0.032
    for k, z in enumerate(levels[:-1]):
        z += 0.0255
        if k == 4:                                             # 顶格：花瓶+几本书
            end = row_of_books(a, 0.08, inner0, inner0 + (inner1 - inner0) * 0.45, z)
            vase(a, 0.0, (end + inner1) / 2, z, "Terracotta", h=0.13, flowers=5, flower="FlowerWhite")
        elif k == 2:                                           # 中格：相框+横放书
            end = row_of_books(a, 0.08, inner0 + (inner1 - inner0) * 0.5, inner1, z)
            a.picture("Posters/art%d" % (1 if w > 1 else 3), (0.01, inner0 + 0.11, z + 0.12), 0.15, 0.19, thick=0.012, back="WalnutDark", tilt=8)
            book_stack(a, 0.0, inner0 + 0.30, z, 3, 80)
        else:
            end = row_of_books(a, 0.09, inner0, inner1 - a.rnd.uniform(0.05, 0.3), z, hmax=0.27)
            if inner1 - end > 0.16:
                a.sphere((0.02, inner1 - 0.08, z + 0.055), 0.055, "Brass" if k % 2 else "Terracotta", seg=24)


@asset("Rug_A", (2.0, 1.4, None), field="CarpetRed", band="CarpetCream")
@asset("Rug_B", (2.0, 1.4, None), field="CarpetBlue", band="CarpetCream")
@asset("Rug_C", (2.0, 1.4, None), field="CarpetOchre", band="CarpetDark")
@asset("Rug_D", (2.0, 1.4, None), field="CarpetGreen", band="CarpetCream")
def rug(a, field, band):
    """短绒毯：外边、回字框、菱格，两头流苏。"""
    a.no_hit()
    L, W = 1.90, 1.40
    a.box((0, 0, 0.006), (L, W, 0.012), field, bevel=0.005, seg=2)
    def ring(inset, t, mat, z):
        x, y = L / 2 - inset, W / 2 - inset
        for s in (-1, 1):
            a.box((s * (x - t / 2), 0, z), (t, 2 * y, 0.003), mat, bevel=0.001, seg=1)
            a.box((0, s * (y - t / 2), z), (2 * x - 2 * t, t, 0.003), mat, bevel=0.001, seg=1)
    ring(0.07, 0.030, band, 0.0125)
    ring(0.13, 0.010, band, 0.0125)
    ring(0.21, 0.012, band, 0.0125)
    for i in range(-2, 3):                                    # 中间一串菱形
        for k, (r, m) in enumerate(((0.15, band), (0.115, field), (0.07, band), (0.035, field))):
            a.prism([(i * 0.29 - r, 0), (i * 0.29, -r * 1.5), (i * 0.29 + r, 0), (i * 0.29, r * 1.5)], 0.003, m, plane="xy", offset=0.0125 + k * 0.0012, bevel=0.0)
    n = 70
    for s in (-1, 1):
        for i in range(n):
            y = (i + 0.5) / n * W - W / 2
            a.tube([(s * L / 2 * 0.998, y, 0.006), (s * (L / 2 + a.rnd.uniform(0.040, 0.05)), y + a.rnd.uniform(-0.008, 0.008), 0.003)], 0.0028, "LinenWhite", seg=5, caps=False)


def pot_plant_leaves(a, z, kind, r=0.21, top=1.172):
    if kind == "ficus":                                        # 琴叶榕：细干+大叶
        stems = [((0.0, 0.0), (0.03, 0.02, 0.62)), ((0.02, -0.02), (-0.04, -0.05, 0.52)), ((-0.02, 0.01), (-0.02, 0.07, 0.45))]
        for (bx, by), (dx, dy, h) in stems:
            p = [(bx, by, z), (bx + dx * 0.4, by + dy * 0.4, z + h * 0.5), (bx + dx, by + dy, z + h)]
            a.tube(p, 0.009, "PlankDark", seg=8, fillet=0.2)
            n = int(h / 0.052)
            for i in range(n):
                t = 0.30 + 0.70 * i / (n - 1)
                ang = i * 2.399 + bx * 50
                l = r * a.rnd.uniform(0.78, 1.0) * (1.0 - 0.35 * t)
                a.leaf((bx + dx * t, by + dy * t, z + h * t), (math.cos(ang), math.sin(ang), 0.5 + 0.9 * t), l + 0.03, (l + 0.03) * 0.62, "Leaf" if i % 3 else "LeafDark", droop=0.9, fold=0.18, tip=2.2)
    elif kind == "palm":                                       # 散尾葵：弧形羽叶
        for i in range(11):
            ang = i * 2.399
            h = a.rnd.uniform(0.55, 0.80)
            out = a.rnd.uniform(0.10, 0.17)
            pts = [(0.01 * math.cos(ang), 0.01 * math.sin(ang), z), (out * 0.4 * math.cos(ang), out * 0.4 * math.sin(ang), z + h * 0.6), (out * math.cos(ang), out * math.sin(ang), z + h * 0.95), (out * 1.35 * math.cos(ang), out * 1.35 * math.sin(ang), z + h * 0.9)]
            a.tube(pts, 0.004, "LeafLight", seg=6, fillet=0.15, caps=False)
            for k in range(9):
                t = 0.35 + 0.62 * k / 8
                if t < 0.6:
                    q = (t / 0.6)
                    px, pz = out * 0.4 * q, h * 0.6 * q
                else:
                    q = (t - 0.6) / 0.4
                    px, pz = out * (0.4 + 0.6 * q), h * (0.6 + 0.35 * q)
                for s in (-1, 1):
                    d = (math.cos(ang) * 0.6 - s * math.sin(ang), math.sin(ang) * 0.6 + s * math.cos(ang), 0.55 - 0.3 * t)
                    a.leaf((px * math.cos(ang), px * math.sin(ang), z + pz), d, 0.13 * (1.25 - t * 0.6), 0.016, "Leaf" if (i + k) % 4 else "LeafLight", droop=0.9, fold=0.4, seg=4)


@asset("Plant_A", (0.42, 0.42, 1.172), kind="ficus", pot="Ceramic")
@asset("Plant_B", (0.42, 0.42, 1.172), kind="palm", pot="Wicker")
def plant(a, kind, pot):
    h = 0.30
    a.lathe([(0, 0), (0.105, 0), (0.115, 0.008), (0.145, h * 0.5), (0.152, h), (0.142, h), (0.138, h - 0.04), (0, h - 0.045)], pot, seg=36, smooth=50)
    a.lathe([(0.139, h - 0.035), (0.07, h - 0.022), (0, h - 0.018)], "Soil", seg=28, smooth=80)
    pot_plant_leaves(a, h - 0.03, kind)
    a.hit(-0.14, 0.14, -0.14, 0.14, 0.0, 0.32)
    a.hit_capsule((0, 0, 0.40), (0, 0, 0.95), 0.12)


@asset("FloorLamp", (0.3, 0.3, 1.66))
def floor_lamp(a):
    a.cyl((0, 0, 0), (0, 0, 0.022), 0.135, "MetalBlack", seg=40, bevel=0.006)
    a.rod((0, 0, 0.02), (0, 0, 1.42), 0.0095, "Brass", seg=16)
    a.sphere((0, 0, 1.30), 0.016, "Brass", seg=16)
    a.lathe([(0.15, 1.36), (0.115, 1.655), (0.112, 1.66), (0.108, 1.655), (0.145, 1.362), (0.15, 1.36)], "LampShade", seg=44, smooth=50)
    a.sphere((0, 0, 1.47), 0.032, "LightPanel", seg=16)
    a.rod((0.03, 0, 1.36), (0.03, 0, 1.18), 0.0012, "Brass", seg=6)
    a.sphere((0.03, 0, 1.175), 0.006, "Brass", seg=10)
    a.hit(-0.13, 0.13, -0.13, 0.13, 0.0, 0.03)
    a.hit_capsule((0, 0, 0.05), (0, 0, 1.6), 0.05)


@asset("ShoeCabinet_A", (0.34, 0.9, None), body="Oak", front="LacWhite")
@asset("ShoeCabinet_B", (0.34, 0.9, None), body="WalnutDark", front="Walnut")
def shoe_cabinet(a, body, front):
    a.span(-0.17, 0.148, -0.45, 0.45, 0.10, 0.932, body, bevel=0.002)
    a.legs(0.12, 0.40, 0.10, body, r=0.018, splay=0.0)
    a.span(-0.17, 0.17, -0.45, 0.45, 0.932, 0.95, body, bevel=0.003, grain="y")
    for c in range(2):
        for r in range(2):
            a.door(0.149, -0.45 + c * 0.45, c * 0.45, 0.103 + r * 0.415, 0.515 + r * 0.415, front, style="slat" if front == "Walnut" else "flat", handle="lip", hmat="Brass")
    bowl(a, 0.0, -0.26, 0.95, "Ceramic", r=0.07, h=0.04, fruit=False)
    for i in range(3):                                          # 碗里的钥匙
        a.tube([(0.01, -0.27 + i * 0.012, 0.975), (0.03, -0.25 + i * 0.012, 0.99)], 0.002, "Brass", seg=5)
    vase(a, -0.02, 0.24, 0.95, "GlossMint" if front != "Walnut" else "Ceramic", h=0.18, flowers=6, flower="FlowerYellow")
    a.hit(-0.17, 0.17, -0.45, 0.45, 0.0, 0.95)


@asset("Dresser_A", (0.49, 1.04, None), body="Oak", front="LacWhite")
@asset("Dresser_B", (0.49, 1.04, None), body="Walnut", front="Walnut")
def dresser(a, body, front):
    a.legs(0.17, 0.43, 0.13, body, r=0.020, splay=0.02)
    a.span(-0.235, 0.195, -0.50, 0.50, 0.13, 0.85, body, bevel=0.002)
    a.span(-0.245, 0.245, -0.52, 0.52, 0.85, 0.89, body, bevel=0.005, grain="y")
    for r in range(3):
        for c in range(2):
            a.door(0.196, -0.5 + c * 0.5, c * 0.5, 0.135 + r * 0.238, 0.371 + r * 0.238, front, thick=0.020, handle="knob", hmat="Brass")
    ring = [(0, 0.26 * math.cos(t * math.pi / 18), 0.30 * math.sin(t * math.pi / 18) + 1.26) for t in range(36)]        # 椭圆梳妆镜
    a.tube([(-0.17 + p[0], p[1], p[2]) for p in ring], 0.012, "Brass", seg=10, closed=True)
    with a.at((-0.17, 0, 1.26)):
        a.prism([(p[1], p[2] - 1.26) for p in ring], 0.008, "Mirror", plane="yz", bevel=0.0, smooth=30)
    a.box((-0.17, 0, 0.925), (0.10, 0.30, 0.07), body, bevel=0.008)
    for y, h, m in ((-0.36, 0.10, "GlassBlue"), (-0.30, 0.07, "FlowerPink"), (-0.40, 0.06, "Brass")):
        a.lathe([(0, 0), (0.022, 0), (0.024, 0.006), (0.024, h * 0.7), (0.010, h * 0.8), (0.010, h), (0, h)], m, seg=18, center=(-0.02, y, 0.89))
    a.box((0.02, 0.33, 0.925), (0.15, 0.20, 0.07), "LeatherRed", bevel=0.008)
    a.box((0.096, 0.33, 0.93), (0.003, 0.03, 0.02), "Brass", bevel=0.001)
    a.hit(-0.245, 0.245, -0.52, 0.52, 0.0, 0.89)
    a.hit(-0.19, -0.15, -0.26, 0.26, 0.89, 1.56)
