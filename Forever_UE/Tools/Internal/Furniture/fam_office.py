# 办公楼家具：工位、办公椅、文件柜、复印机、白板、会议桌、讲台、投影幕、前台、机柜、更衣柜、接待沙发。
# 坐标约定见flib.py：+X正面、原点底面中心。工位的坐人一侧是+X，屏风在-X。
import math

from mathutils import Vector

from flib import asset, frame
from fam_home import book_stack, ellipse_loft, laptop, mug, pencil_cup, rounded, vase
from fam_common import BARCODE, LINES, crop, glass_door, leaf_batch, screw, sheet, sweep_frame, water_bottle

CHART = crop("_chart", "Posters/whiteboard", 0.50, 0.97, 0.18, 0.90)
LED_ROW = crop("_ledrow", "Signs/leds", 0.0, 1.0, 0.02, 0.18)
LED_BLOCK = crop("_ledblock", "Signs/leds", 0.0, 0.5, 0.0, 0.5)


# ------------------------------------------------------------------ 桌上的办公小件
def keyboard(a, x, y, z, rot=0.0, body="PlasticBlack", keys="PlasticDark"):
    """真键帽的键盘，坐人一侧在+X。"""
    u = 0.0186
    rows = [[1] + [0.4] + [1] * 12 + [1.6], [1] * 13 + [2], [1.5] + [1] * 12 + [1.5], [1.75] + [1] * 11 + [2.25], [2.25] + [1] * 10 + [2.75], [1.25, 1.25, 1.25, 6.25, 1.25, 1.25, 1.25, 1.25]]
    W = 15 * u + 0.012 + 4 * u
    with a.at((x, y, z), (0, 0, rot)):
        with a.at((0, 0, 0.004), (0, 3.5, 0)):
            a.box((0, 0, 0.007), (0.130, W + 0.016, 0.013), body, bevel=0.003)
            for r, row in enumerate(rows):
                cx = -0.048 + r * 0.0192
                cy = -W / 2
                for i, k in enumerate(row):
                    if not (r == 0 and i == 1):
                        a.box((cx, cy + k * u / 2, 0.0165), (0.0165, k * u - 0.0024, 0.0075), "PlasticGrey" if (r, i) in ((0, 0), (3, len(row) - 1)) else keys, bevel=0.0016, seg=1)
                    cy += k * u
                if r:
                    for i in range(4):
                        a.box((cx, W / 2 - (3.5 - i) * u, 0.0165), (0.0165, u - 0.0024, 0.0075), keys, bevel=0.0016, seg=1)
            a.sphere((-0.048, W / 2 - 0.012, 0.0138), 0.0018, "LedGreen", seg=6)


def mouse(a, x, y, z, mat="PlasticBlack", pad="CottonBlack"):
    if pad:
        a.prism(rounded(0.20, 0.23, 0.012), 0.003, pad, plane="xy", offset=0.0015, bevel=0.0008, seg=1, loc=(x, y, z), smooth=60)
    with a.at((x, y, z + 0.003), (0, 0, 4)):
        ellipse_loft(a, [(0, 0, 0, 0.0005), (0, 0.054, 0.030, 0.0005), (0, 0.056, 0.032, 0.008), (0.002, 0.050, 0.029, 0.022), (0.006, 0.034, 0.020, 0.032), (0.008, 0.0, 0.0, 0.035)], mat, seg=28)
        a.cyl((-0.028, -0.004, 0.0265), (-0.028, 0.004, 0.0265), 0.007, "RubberGrey", seg=14)


def monitor(a, x, y, z, tile, w=0.55, rot=0.0, stand=True, body="PlasticBlack", low=0.0):
    """显示器，画面朝+X。z=桌面；stand=False时只有面板(挂臂)，low=面板下沿离桌面。"""
    h = w * 0.6 + 0.012
    low = low or 0.125
    with a.at((x, y, z), (0, 0, rot)):
        zc = low + h / 2
        a.box((0.004, 0, zc), (0.016, w, h), body, bevel=0.003)
        a.box((-0.016, 0, zc - 0.01), (0.030, w * 0.62, h * 0.62), body, bevel=0.012, seg=3)
        for i in range(7):
            a.box((-0.0315, 0, zc + 0.035 + i * 0.007), (0.001, w * 0.4, 0.003), "Black", bevel=0, seg=1)
        a.box((0.0124, 0, zc + 0.004), (0.0012, w - 0.008, h - 0.016), "GlossBlack", bevel=0.0003, seg=1)
        a.picture(tile, (0.0134, 0, zc + 0.005), w - 0.018, (w - 0.018) * 0.578)
        a.sphere((0.0124, w / 2 - 0.02, low + 0.006), 0.0016, "LedGreen", seg=6)
        if stand:
            a.box((-0.040, 0, (low + 0.12) / 2), (0.016, 0.055, low + 0.11), "Alu", bevel=0.004, grain="z")
            a.prism(rounded(0.18, 0.24, 0.03), 0.010, "Alu", plane="xy", offset=0.005, bevel=0.003, loc=(-0.02, 0, 0), smooth=60)
            a.box((-0.030, 0, zc - 0.02), (0.025, 0.07, 0.07), body, bevel=0.004)


def desk_phone(a, x, y, z, rot=0.0):
    """座机：斜面机身、听筒、按键、卷线。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.prism([(-0.095, 0.0), (0.095, 0.0), (0.095, 0.018), (-0.080, 0.062), (-0.095, 0.055)], 0.185, "PlasticDark", plane="xz", bevel=0.005, smooth=30)
        ang = math.degrees(math.atan2(0.044, 0.175))
        with a.at((0.0075, 0, 0.040), (0, ang, 0)):
            a.picture("Screens/clock", (-0.055, 0.030, 0.0012), 0.095, 0.036, face="+z")
            for r in range(4):
                for c in range(3):
                    a.box((-0.018 + r * 0.021, 0.002 + c * 0.022, 0.002), (0.014, 0.016, 0.006), "PlasticGrey", bevel=0.002, seg=1)
                a.box((-0.018 + r * 0.021, 0.074, 0.002), (0.012, 0.018, 0.005), "PlasticBlue" if r == 0 else "PlasticGrey", bevel=0.002, seg=1)
            a.box((0, -0.060, 0.026), (0.185, 0.034, 0.020), "PlasticBlack", bevel=0.009, seg=4)                          # 听筒
            for q in (-0.075, 0.075):
                a.box((q, -0.060, 0.013), (0.042, 0.044, 0.026), "PlasticBlack", bevel=0.008, seg=3)
        pts = []                                                  # 卷线从听筒绕回机身
        for i in range(90):
            t = i / 89
            c = Vector((0.10 + 0.035 * math.sin(math.pi * t), -0.062 + 0.10 * t, 0.010))
            ph = t * 2 * math.pi * 14
            pts.append(c + Vector((0.0035 * math.cos(ph), 0.0, 0.0035 * math.sin(ph) - 0.001)))
        a.tube(pts, 0.0014, "PlasticBlack", seg=5)


def papers(a, x, y, z, n=10, rot=0.0, tile="Books/paper"):
    """一叠A4，最上面几张错开。长边沿X(坐人一侧看是正的)。"""
    with a.at((x, y, z), (0, 0, rot)):
        h = n * 0.0011
        a.box((0, 0, h / 2), (0.295, 0.208, h), "Wax", bevel=0.0006, seg=1)
        for i in range(2):
            with a.at((a.rnd.uniform(-0.008, 0.008), a.rnd.uniform(-0.008, 0.008), h + 0.0006 + i * 0.0010), (0, 0, a.rnd.uniform(-7, 7))):
                a.box((0, 0, 0), (0.297, 0.21, 0.0008), "Wax", bevel=0, seg=1)
                a.picture(tile if i else LINES, (0, 0, 0.0007), 0.206, 0.292, face="+z")


def binder(a, x, y, z, w=0.06, h=0.30, d=0.26, color="LacNavy", lean=0.0):
    """档案夹，书脊朝+X(x=书脊面)，y=左下角。lean=靠向-Y倾斜的度数。"""
    with a.at((x, y, z), (lean, 0, 0)):
        a.box((-d / 2, w / 2, h / 2), (d, w - 0.002, h), color, bevel=0.003, grain="z")
        a.box((-d / 2 - 0.002, w / 2, h / 2 + 0.0005), (d - 0.008, w - 0.011, h + 0.002), "Wax", bevel=0.0005, seg=1)
        lw = w * 0.66
        a.box((0.0004, w / 2, h * 0.64), (0.0012, lw, h * 0.40), "LacWhite", bevel=0.0003, seg=1)
        a.picture(LINES, (0.0014, w / 2, h * 0.66), lw * 0.86, h * 0.20)
        a.box((0.0012, w / 2, h * 0.80), (0.0008, lw * 0.86, h * 0.035), color, bevel=0, seg=1)
        m = frame((0.0, w / 2, h * 0.22), (1, 0, 0))              # 抽拉圆孔
        a.lathe([(0.0115, 0), (0.0115, 0.0018), (0.0088, 0.0018), (0.0088, 0.0004), (0, 0.0004)], "Chrome", seg=18, matrix=m)
        a.lathe([(0.0086, 0.0006), (0, 0.0006)], "Black", seg=18, matrix=m)


def rect_frame(a, y, x0, x1, z0, z1, w, t, mat):
    """竖着的口字框(XZ面)，w=沿Y的宽，t=料厚。flib的tube扫方条时在拐角会连宽度一起放大，所以用四根方料拼。"""
    a.span(x0, x1, y - w / 2, y + w / 2, z0, z0 + t, mat, bevel=0.003)
    a.span(x0, x1, y - w / 2, y + w / 2, z1 - t, z1, mat, bevel=0.003)
    for x in (x0 + t / 2, x1 - t / 2):
        a.box((x, y, (z0 + z1) / 2), (t - 0.0006, w - 0.0006, z1 - z0 - 2 * t + 0.004), mat, bevel=0.002)


BINDERS = ["LacNavy", "PlasticBlue", "LacCharcoal", "PlasticBlue", "LacGreen", "LacRed", "LacNavy", "PlasticGrey", "LacYellow"]


def binder_row(a, x, y0, y1, z, h=0.30, d=0.26, fill=1.0, colors=None):
    """一排档案夹，留空时最后一本斜靠。"""
    colors = colors or BINDERS
    y, end, i = y0, y0 + (y1 - y0) * fill, a.rnd.randrange(len(colors))
    while True:
        w = a.rnd.choice((0.045, 0.062, 0.062, 0.075))
        if y + w > end:
            break
        binder(a, x - a.rnd.uniform(0, 0.008), y, z, w - 0.001, h, d, colors[(i // 3) % len(colors)] if a.rnd.random() < 0.75 else a.rnd.choice(colors))
        y += w
        i += 1
    if y1 - y > 0.13:
        binder(a, x - 0.004, y + 0.072, z + 0.001, 0.055, h * 0.98, d, a.rnd.choice(colors), lean=13)
        y += 0.135
    return y


def archive_box(a, x, y, z, w, h, d, rot=0.0):
    with a.at((x - d / 2, y + w / 2, z), (0, 0, rot)):
        a.box((0, 0, h / 2), (d, w, h), "Cardboard", bevel=0.002, grain="y")
        a.box((0, 0, h - 0.018), (d + 0.006, w + 0.006, 0.036), "Cardboard", bevel=0.002, grain="y")
        a.picture("Goods/label", (d / 2 + 0.0010, 0, h * 0.42), w * 0.5, w * 0.34)
        a.box((d / 2 + 0.0034, 0, h * 0.80), (0.0012, 0.07, 0.018), "Black", bevel=0, seg=1)


def desk_plant(a, x, y, z, pot="Ceramic", h=0.16):
    """桌面小绿植：圆盆+一丛小叶。"""
    a.lathe([(0, 0), (0.036, 0), (0.042, 0.004), (0.050, 0.075), (0.047, 0.078), (0.044, 0.062), (0, 0.058)], pot, seg=28, center=(x, y, z), smooth=50)
    a.lathe([(0.0445, 0.062), (0, 0.066)], "Soil", seg=20, center=(x, y, z))
    items = {"Leaf": [], "LeafLight": []}
    for i in range(34):
        t, k = i * 2.399, math.sqrt((i + 0.5) / 34)
        top = Vector((x + 0.062 * k * math.cos(t), y + 0.062 * k * math.sin(t), z + 0.075 + h * (1 - 0.55 * k * k) * a.rnd.uniform(0.6, 1)))
        a.tube([(x + 0.015 * math.cos(t), y + 0.015 * math.sin(t), z + 0.06), top], 0.0013, "LeafLight", seg=4, caps=False)
        for j in range(2):
            items["Leaf" if (i + j) % 3 else "LeafLight"].append((top, (math.cos(t + j * 2), math.sin(t + j * 2), 0.35), a.rnd.uniform(0.045, 0.06), 0.034, 0.0))
    for m, it in items.items():
        leaf_batch(a, it, m)


def pedestal(a, x0, x1, y0, y1, top, body, front, drawers=(0.11, 0.11, 0.27)):
    """带轮活动柜，抽屉朝+X。"""
    a.span(x0, x1 - 0.018, y0, y1, 0.055, top, body, bevel=0.003)
    z = top - 0.004
    for i, h in enumerate(drawers):
        h = h / sum(drawers) * (top - 0.065)
        a.door(x1 - 0.0175, y0 + 0.001, y1 - 0.001, z - h, z, front, thick=0.0175)
        a.box((x1 - 0.001, (y0 + y1) / 2, z - 0.020), (0.004, 0.11, 0.013), "PlasticDark", bevel=0.001, seg=1)
        a.span(x1 - 0.003, x1 + 0.003, (y0 + y1) / 2 - 0.055, (y0 + y1) / 2 + 0.055, z - 0.0145, z - 0.012, "Steel", bevel=0.0008, seg=1)
        if i == 0:
            a.cyl((x1 - 0.001, y1 - 0.035, z - 0.022), (x1 + 0.003, y1 - 0.035, z - 0.022), 0.008, "Chrome", seg=18)
            a.box((x1 + 0.0032, y1 - 0.035, z - 0.022), (0.0006, 0.002, 0.008), "Black", bevel=0, seg=1)
        z -= h
    for x in (x0 + 0.05, x1 - 0.06):
        for y in (y0 + 0.045, y1 - 0.045):
            a.box((x, y, 0.048), (0.030, 0.030, 0.016), "MetalDark", bevel=0.002)
            for s in (-1, 1):
                a.cyl((x, y + s * 0.004, 0.022), (x, y + s * 0.016, 0.022), 0.022, "PlasticBlack", seg=18)


# ------------------------------------------------------------------ 工位
@asset("Workstation_A", (0.75, 1.40, None), top="OakPale", fabric="TweedGrey", leg="MetalWhite", front="MetalWhite", dual=False)
@asset("Workstation_B", (0.75, 1.40, None), top="Walnut", fabric="TweedTeal", leg="MetalBlack", front="MetalDark", dual=True)
def workstation(a, top, fabric, leg, front, dual):
    W, xb, xf, zt = 1.40, -0.335, 0.375, 0.745
    # 屏风：铝框+两面软包，分左右两块，桌面以下是薄金属挡板
    xs = -0.355
    a.box((xs, 0, 1.189), (0.036, W, 0.022), "Alu", bevel=0.005, grain="y")
    for y in (-W / 2 + 0.011, 0, W / 2 - 0.011):
        a.box((xs, y, 0.590 if y else 0.96), (0.036, 0.022, 1.18 if y else 0.44), "Alu", bevel=0.004, grain="z")
    a.box((xs, 0, 0.732), (0.032, W - 0.04, 0.022), "Alu", bevel=0.003, grain="y")
    for s in (-1, 1):
        a.cushion((xs, s * 0.3445, 0.960), (0.437, 0.664, 0.038), fabric, puff=0.004, round_=0.014, rot=(0, 90, 0), wrinkle=0.0, res=0.06)
        a.cyl((xs, s * (W / 2 - 0.02), 0.0), (xs, s * (W / 2 - 0.02), 0.014), 0.018, "PlasticBlack", seg=18)
        a.box((xs, s * 0.3445, 0.50), (0.012, 0.662, 0.43), leg, bevel=0.003)
    # 桌面和钢架
    a.span(xb, xf, -W / 2 + 0.002, W / 2 - 0.002, zt - 0.025, zt, top, bevel=0.003, grain="y")
    for s in (-1, 1):
        y = s * (W / 2 - 0.05)
        rect_frame(a, y, xb + 0.025, xf - 0.035, 0.010, 0.7205, 0.042, 0.030, leg)
        for x in (xb + 0.06, xf - 0.07):
            a.cyl((x, y, 0), (x, y, 0.012), 0.016, "Rubber", seg=16)
    for x in (xb + 0.06, xf - 0.09):
        a.box((x, 0, 0.700), (0.03, W - 0.12, 0.036), leg, bevel=0.003)
    a.box((xb + 0.12, -0.10, 0.655), (0.11, 0.80, 0.004), "Grille", bevel=0.001, uvscale=2.0)                                   # 走线槽
    for x in (xb + 0.066, xb + 0.174):
        a.box((x, -0.10, 0.675), (0.004, 0.80, 0.044), leg, bevel=0.001)
    a.box((xb + 0.12, -0.02, 0.672), (0.05, 0.22, 0.030), "PlasticWhite", bevel=0.005)                                           # 槽里的插排
    for i in range(4):
        a.box((xb + 0.12, -0.10 + i * 0.05, 0.6875), (0.024, 0.026, 0.002), "Black", bevel=0, seg=1)
    sd = 1 if not dual else -1
    y0, y1 = sorted((sd * (W / 2 - 0.085), sd * (W / 2 - 0.475)))
    pedestal(a, xb + 0.12, xf - 0.06, y0, y1, 0.62, front, front if dual else "LacWhite")
    # 过线孔
    a.lathe([(0.032, 0), (0.032, 0.003), (0.024, 0.003), (0.024, 0.0005), (0, 0.0005)], "PlasticBlack", seg=28, center=(xb + 0.055, -sd * 0.05, zt))
    if not dual:
        my = -0.06
        monitor(a, -0.13, my, zt, "Screens/desk1", w=0.56, rot=2)
        a.tube([(-0.165, my + 0.02, zt + 0.22), (-0.24, my + 0.02, zt + 0.12), (xb + 0.06, -0.04, zt + 0.03), (xb + 0.055, -0.05, zt - 0.02)], 0.0035, "PlasticBlack", seg=8, fillet=0.06)
        keyboard(a, 0.17, my, zt, 1)
        mouse(a, 0.19, my + 0.33, zt)
        a.tube([(0.135, my + 0.33, zt + 0.012), (0.02, my + 0.31, zt + 0.004), (-0.10, my + 0.22, zt + 0.004), (-0.22, my + 0.10, zt + 0.004)], 0.0016, "PlasticBlack", seg=6, fillet=0.1)
        desk_phone(a, 0.02, -0.52, zt, 14)
        papers(a, 0.19, -0.48, zt, 8, 8)
        a.cyl((0.12, -0.46, zt + 0.0165), (0.25, -0.50, zt + 0.0165), 0.0045, "GlossBlue", seg=10)
        mug(a, 0.03, 0.42, zt, "GlossMint")
        # 文件托盘两层
        for k in range(2):
            z = zt + 0.004 + k * 0.075
            a.box((-0.17, 0.545, z + 0.002), (0.25, 0.23, 0.003), "MetalBlack", bevel=0.001, seg=1)
            for q, r in ((0.43, 0.22), (0.66, 0.22)):
                a.box((-0.17, q, z + 0.012), (0.25, 0.003, 0.022), "MetalBlack", bevel=0.001, seg=1)
            a.box((-0.294, 0.545, z + 0.012), (0.003, 0.23, 0.022), "MetalBlack", bevel=0.001, seg=1)
            for p in (-0.28, -0.06):
                for q in (0.432, 0.658):
                    if k == 0:
                        a.rod((p, q, z), (p, q, z + 0.078), 0.003, "MetalBlack", seg=6)
            a.box((-0.165, 0.545, z + 0.009 + k * 0.002), (0.21, 0.205, 0.011 + k * 0.004), "Wax", bevel=0.001, seg=1)
            a.picture(LINES, (-0.165, 0.545, z + 0.0155 + k * 0.004), 0.20, 0.205, face="+z")
        pencil_cup(a, -0.20, -0.42, zt)
        for q, z, t in ((0.22, 1.03, "Books/paper"), (0.43, 1.06, CHART)):     # 屏风上钉的纸
            a.picture(t, (xs + 0.0222, q, z), 0.15 if t != CHART else 0.20, 0.21 if t != CHART else 0.15)
            a.sphere((xs + 0.026, q, z + (0.095 if t != CHART else 0.065)), 0.006, "GlossRed" if t != CHART else "GlossYellow", seg=10)
    else:
        px = -0.245                                               # 双屏臂：夹桌立柱+两节臂
        a.box((px, 0, zt + 0.008), (0.09, 0.10, 0.016), "MetalBlack", bevel=0.004)
        a.cyl((px, 0, zt), (px, 0, zt + 0.40), 0.016, "Alu", seg=20)
        a.cyl((px, 0, zt + 0.268), (px, 0, zt + 0.312), 0.026, "MetalBlack", seg=24)
        for s, t, r in ((-1, "Screens/desk0", 14), (1, "Screens/desk2", -14)):
            ex, ey = px + 0.035, s * 0.16
            mx, my = -0.15, s * 0.255
            a.tube([(px, 0, zt + 0.29), (ex, ey, zt + 0.29)], None, "Alu", flat=(0.030, 0.024))
            a.cyl((ex, ey, zt + 0.268), (ex, ey, zt + 0.335), 0.017, "MetalBlack", seg=20)
            a.tube([(ex, ey, zt + 0.318), (mx - 0.045, my, zt + 0.318)], None, "Alu", flat=(0.028, 0.022))
            a.cyl((mx - 0.065, my, zt + 0.318), (mx - 0.03, my, zt + 0.318), 0.022, "MetalBlack", seg=20)
            monitor(a, mx, my, zt, t, w=0.50, rot=r, stand=False, low=0.150)
        keyboard(a, 0.18, -0.02, zt, -2, body="Alu", keys="PlasticWhite")
        mouse(a, 0.20, 0.29, zt, mat="PlasticWhite", pad="LeatherBrown")
        y = 0.40                                                  # 一排档案夹靠屏风，书挡
        a.prism([(-0.30, zt), (-0.10, zt), (-0.10, zt + 0.02), (-0.27, zt + 0.18), (-0.30, zt + 0.18)], 0.004, "MetalBlack", plane="xz", offset=0.555, bevel=0.001)
        for w, c in ((0.045, "LacRed"), (0.062, "LacNavy"), (0.028, "LacYellow")):
            binder(a, -0.095, 0.5585 + (0.0 if c == "LacRed" else 0.0455 if c == "LacNavy" else 0.108), zt, w, 0.235, 0.20, c)
        desk_plant(a, -0.15, -0.60, zt, "Ceramic")
        desk_phone(a, 0.11, -0.50, zt, 10)
        papers(a, 0.19, 0.555, zt, 6, -9)
        mug(a, 0.02, 0.50, zt, "GlossCream")
        a.prism(rounded(0.145, 0.07, 0.008), 0.008, "GlossBlack", plane="xy", offset=0.004, bevel=0.002, loc=(0.28, -0.34, zt), rot=(0, 0, 10), smooth=60)      # 手机
        a.lathe([(0.0, 0.0), (0.045, 0.0), (0.045, 0.012), (0, 0.012)], "Plywood", seg=24, center=(-0.02, -0.345, zt))
        desk = [(0.22, 1.03, "Posters/art3", 0.13, 0.17), (0.45, 1.05, CHART, 0.20, 0.15), (-0.5, 1.04, "Books/paper", 0.15, 0.21)]
        for q, z, t, w, h in desk:
            a.picture(t, (xs + 0.0222, q, z), w, h)
            a.sphere((xs + 0.026, q, z + h / 2 - 0.012), 0.006, "GlossYellow", seg=10)
    a.hit(-0.375, -0.335, -W / 2, W / 2, 0.0, 1.20)
    a.hit(xb, xf, -W / 2, W / 2, 0.68, zt)
    a.hit(xb + 0.12, xf - 0.06, y0, y1, 0.0, 0.68)
    a.hit(xb + 0.02, xf - 0.03, -sd * (W / 2 - 0.05) - 0.025, -sd * (W / 2 - 0.05) + 0.025, 0.0, 0.68)
    if dual:
        a.hit(-0.28, -0.10, -0.50, 0.50, zt, zt + 0.46)
    else:
        a.hit(-0.20, -0.10, -0.34, 0.22, zt, zt + 0.46)


# ------------------------------------------------------------------ 办公椅
def star_base(a, R, metal, hub=0.030, z=0.105, wheel="PlasticBlack"):
    """五星脚+双轮脚轮+气杆。"""
    for k in range(5):
        d = 72 * k
        t = math.radians(d)
        c, s = math.cos(t), math.sin(t)
        with a.at((0, 0, 0), (0, 0, d)):
            a.prism([(0.015, z - 0.032), (0.015, z + 0.006), (0.06, z + 0.008), (R + 0.012, 0.076), (R + 0.012, 0.060), (0.10, z - 0.022)], 0.036, metal, plane="xz", bevel=0.006, seg=3, smooth=40)
            a.rod((R, 0, 0.034), (R, 0, 0.064), 0.0055, "Steel")
        with a.at((R * c, R * s, 0), (0, 0, d + a.rnd.uniform(40, 130))):
            for q in (-1, 1):
                a.cyl((0.012, q * 0.006, 0.026), (0.012, q * 0.023, 0.026), 0.026, wheel, seg=22, bevel=0.004)
                a.cyl((0.012, q * 0.0225, 0.026), (0.012, q * 0.0242, 0.026), 0.012, "PlasticGrey", seg=16)
            a.box((0.006, 0, 0.045), (0.034, 0.050, 0.012), "PlasticDark", bevel=0.005, seg=3)
            a.box((0.0, 0, 0.034), (0.018, 0.011, 0.028), "PlasticDark", bevel=0.003)
    a.lathe([(0, z - 0.034), (hub * 1.25, z - 0.034), (hub * 1.35, z - 0.010), (hub * 1.2, z + 0.012), (hub, z + 0.020), (0, z + 0.020)], metal, seg=32, smooth=50)
    a.lathe([(0.027, z + 0.015), (0.026, z + 0.10), (0.023, z + 0.10), (0.022, z + 0.17), (0.0145, z + 0.17), (0.0145, 0.40), (0, 0.40)], "PlasticBlack", seg=24)
    a.cyl((0, 0, z + 0.165), (0, 0, 0.395), 0.0142, "Chrome", seg=18)


@asset("OfficeChair_A", (0.60, 0.60, None), seat="TweedCharcoal", trim="LeatherBlack")
def office_chair_a(a, seat, trim):
    """网背转椅：背框绷一条条网带，腰托，可调扶手。"""
    star_base(a, 0.268, "PlasticBlack")
    a.box((-0.01, 0, 0.405), (0.22, 0.15, 0.045), "MetalBlack", bevel=0.010, seg=3)                                          # 底盘机构
    a.rod((0.02, 0.06, 0.40), (0.04, 0.235, 0.395), 0.005, "Steel")
    a.box((0.042, 0.245, 0.395), (0.026, 0.045, 0.010), "PlasticBlack", bevel=0.004)
    a.rod((0.02, -0.06, 0.40), (0.0, -0.20, 0.395), 0.005, "Steel")
    a.cyl((0.0, -0.20, 0.395), (-0.004, -0.235, 0.394), 0.012, "PlasticBlack", seg=14)
    a.prism(rounded(0.47, 0.48, 0.10), 0.014, "PlasticBlack", plane="xy", offset=0.437, bevel=0.005, smooth=60, loc=(0.02, 0, 0))
    a.cushion((0.025, 0, 0.478), (0.49, 0.50, 0.085), seat, puff=0.018, round_=0.040, dent=0.012, wrinkle=0.002, piping=trim)
    a.cushion((0.215, 0, 0.468), (0.10, 0.46, 0.062), seat, puff=0.004, round_=0.030, wrinkle=0, rot=(0, 14, 0))                 # 前沿瀑布边

    def S(u, v):                                                  # 背面：v=0下 1上，中间后凹、腰部前凸
        s = 2 * u - 1
        hw = 0.195 + 0.035 * math.sin(min(1, v * 1.35) * math.pi / 2) - 0.030 * v ** 4
        x = -0.195 + 0.040 * math.sin(math.pi * min(1, v / 0.62)) * (1 if v < 0.62 else 0) - 0.085 * v ** 1.6 + 0.042 * s * s
        return Vector((x, s * hw, 0.545 + 0.515 * v))
    rim = [S(0, v / 12) for v in range(13)] + [S(u / 8, 1) + Vector((0, 0, 0.018 * math.sin(math.pi * u / 8))) for u in range(1, 8)] + [S(1, 1 - v / 12) for v in range(13)] + [S(1 - u / 8, 0) for u in range(1, 8)]
    a.tube(rim, 0.0125, "PlasticBlack", seg=12, closed=True, fillet=0.03)
    n = 40
    for i in range(n):                                           # 网带
        v = 0.02 + 0.97 * i / (n - 1)
        sheet(a, lambda u, w, v=v: S(u, min(1.0, max(0.0, v + (w - 0.5) * 0.0165))), 10, 1, "CottonBlack", thick=0.0016, smooth=180)
    for i in range(9):
        u = 0.1 + 0.8 * i / 8
        a.tube([S(u, k / 9) - Vector((0.0018, 0, 0)) for k in range(10)], 0.0010, "PlasticDark", seg=4, caps=False)
    with a.at((-0.205, 0, 0.665), (0, 3, 0)):                     # 腰托
        a.cushion((0.0, 0, 0), (0.085, 0.30, 0.030), trim, puff=0.008, round_=0.014, rot=(0, 90, 0), wrinkle=0.001)
    spine = [(-0.10, 0, 0.405), (-0.215, 0, 0.415), (-0.262, 0, 0.56), (-0.268, 0, 0.72)]
    a.tube(spine, None, "PlasticBlack", flat=(0.070, 0.022), fillet=0.08)
    for s in (-1, 1):
        a.tube([(-0.266, 0, 0.70), (-0.268, s * 0.10, 0.775), S(0.5 + s * 0.5, 0.60) - Vector((0.006, 0, 0))], None, "PlasticBlack", flat=(0.012, 0.034), fillet=0.06)
        a.box((-0.235, s * 0.07, 0.665), (0.05, 0.018, 0.022), "PlasticBlack", bevel=0.003)
        # 扶手：L形支架+升降套+软垫
        y = s * 0.272
        a.tube([(0.00, s * 0.10, 0.425), (0.00, y, 0.425), (0.00, y, 0.56)], None, "PlasticBlack", flat=(0.050, 0.016), fillet=0.04)
        a.box((0.0, y, 0.585), (0.062, 0.030, 0.12), "PlasticDark", bevel=0.006, seg=3)
        a.box((0.0, y, 0.645), (0.048, 0.018, 0.05), "Alu", bevel=0.003)
        a.box((0.005, y + s * 0.0155, 0.60), (0.016, 0.004, 0.022), "PlasticGrey", bevel=0.001, seg=1)
        a.cushion((0.015, y - s * 0.008, 0.682), (0.245, 0.072, 0.030), "PlasticBlack", puff=0.005, round_=0.030, wrinkle=0)
    a.hit(-0.20, 0.27, -0.24, 0.24, 0.39, 0.52)
    a.hit(-0.29, -0.17, -0.23, 0.23, 0.52, 1.06)
    a.hit_capsule((0, 0, 0.06), (0, 0, 0.36), 0.05)
    a.hit(-0.22, 0.22, -0.22, 0.22, 0.0, 0.09)
    for s in (-1, 1):
        a.hit(-0.10, 0.13, s * 0.268 - 0.032, s * 0.268 + 0.032, 0.52, 0.70)


@asset("OfficeChair_B", (0.62, 0.62, None), hide="LeatherBrown", wood="WalnutDark")
def office_chair_b(a, hide, wood):
    """老板椅：分段鼓起的厚皮背、头枕、木饰扶手、镀铬五星脚。"""
    star_base(a, 0.280, "Chrome", hub=0.034)
    a.box((-0.01, 0, 0.405), (0.26, 0.20, 0.05), "MetalBlack", bevel=0.010, seg=3)
    a.rod((0.02, 0.08, 0.40), (0.03, 0.26, 0.392), 0.005, "Chrome")
    a.cyl((0.03, 0.26, 0.392), (0.03, 0.285, 0.391), 0.010, "PlasticBlack", seg=14)
    a.box((0.02, 0, 0.436), (0.42, 0.42, 0.024), "PlasticBlack", bevel=0.008, seg=3)
    a.cushion((0.030, 0, 0.497), (0.52, 0.51, 0.125), hide, puff=0.028, round_=0.055, piping=hide, dent=0.018, wrinkle=0.005, res=0.03)
    a.cushion((0.235, 0, 0.487), (0.115, 0.47, 0.10), hide, puff=0.008, round_=0.048, wrinkle=0.004)
    with a.at((-0.180, 0, 0.500), (0, -11, 0)):
        a.cushion((-0.040, 0, 0.315), (0.64, 0.49, 0.055), hide, puff=0.008, round_=0.026, rot=(0, 90, 0), wrinkle=0.002, piping=hide)     # 背壳
        for k, (z, h, w, t) in enumerate(((0.095, 0.185, 0.47, 0.125), (0.262, 0.165, 0.475, 0.115), (0.418, 0.160, 0.46, 0.105), (0.565, 0.150, 0.41, 0.120))):
            a.cushion((0.018 + (0.010 if k == 3 else 0), 0, z), (h, w, t), hide, puff=0.030, round_=0.048, rot=(0, 90, 0), wrinkle=0.006, res=0.028)
            for s in (-1, 1):                                     # 缝线处的拉褶
                a.tube([(0.030, s * 0.13, z - h / 2 + 0.004), (0.058, s * 0.13, z - h * 0.15)], 0.0018, hide, seg=5)
        for z in (0.12, 0.30):
            for s in (-1, 1):
                screw(a, (-0.0665, s * 0.12, z), "-x", r=0.006, mat="Chrome")
    a.tube([(-0.10, 0, 0.405), (-0.225, 0, 0.415), (-0.262, 0, 0.58), (-0.295, 0, 0.78)], None, "Chrome", flat=(0.09, 0.012), fillet=0.07)
    for s in (-1, 1):                                            # 扶手：镀铬环+木面+皮垫
        y = s * 0.278
        a.tube([(0.14, s * 0.21, 0.440), (0.17, y, 0.445), (0.155, y, 0.655), (-0.165, y, 0.685), (-0.175, y, 0.470), (-0.14, s * 0.21, 0.440)], None, "Chrome", flat=(0.034, 0.010), fillet=0.05)
        a.box((-0.005, y, 0.679), (0.325, 0.050, 0.016), wood, bevel=0.006, seg=3, rot=(0, 5.0, 0))
        a.cushion((0.0, y, 0.699), (0.27, 0.052, 0.034), hide, puff=0.006, round_=0.020, wrinkle=0.002, rot=(0, 5.0, 0))
    a.hit(-0.20, 0.29, -0.25, 0.25, 0.39, 0.56)
    a.hit(-0.34, -0.14, -0.24, 0.24, 0.56, 1.14)
    a.hit_capsule((0, 0, 0.06), (0, 0, 0.36), 0.05)
    a.hit(-0.23, 0.23, -0.23, 0.23, 0.0, 0.09)
    for s in (-1, 1):
        a.hit(-0.17, 0.16, s * 0.278 - 0.028, s * 0.278 + 0.028, 0.45, 0.715)


# ------------------------------------------------------------------ 文件柜
@asset("FileCabinet_A", (0.45, 0.90, 1.85), body="MetalWhite")
def file_cabinet_a(a, body):
    """上玻璃门下铁门的文件柜，里面是档案夹和档案箱。"""
    x0, x1, w, h, zm = -0.225, 0.200, 0.45, 1.85, 0.79
    a.span(x0 + 0.01, x1 - 0.02, -w + 0.01, w - 0.01, 0.0, 0.05, "MetalDark", bevel=0.002)
    for s in (-1, 1):
        a.span(x0, x1, *sorted((s * w, s * (w - 0.016))), 0.05, h, body, bevel=0.003)
    a.span(x0, x0 + 0.006, -w + 0.015, w - 0.015, 0.05, h - 0.01, body, bevel=0)
    for z0, z1 in ((0.05, 0.075), (zm, zm + 0.025), (h - 0.03, h)):
        a.span(x0 + 0.002, x1, -w + 0.015, w - 0.015, z0, z1, body, bevel=0.002)
    for i in range(2):                                           # 下门：加强筋框、百叶、锁把手
        y0, y1 = (-w + 0.002, -0.0005) if i == 0 else (0.0005, w - 0.002)
        a.door(x1 + 0.001, y0, y1, 0.056, zm + 0.010, body, thick=0.020)
        c = (y0 + y1) / 2
        sweep = [(0, 0.0), (0.004, 0.004), (0.010, 0.004), (0.014, 0.0)]
        sweep_frame(a, 0.33, 0.50, sweep, body, center=(x1 + 0.0208, c, 0.36))
        for k in range(5):
            a.box((x1 + 0.0212, c, 0.665 + k * 0.016), (0.0012, 0.12, 0.005), "Black", bevel=0, seg=1)
            a.box((x1 + 0.0225, c, 0.669 + k * 0.016), (0.005, 0.125, 0.0035), body, bevel=0.001, seg=1, rot=(0, 35, 0))
    ly = 0.045
    a.box((x1 + 0.0235, ly, 0.47), (0.005, 0.034, 0.15), "PlasticDark", bevel=0.002)
    a.box((x1 + 0.0255, ly, 0.485), (0.006, 0.018, 0.09), "Chrome", bevel=0.0028)
    a.cyl((x1 + 0.024, ly, 0.415), (x1 + 0.028, ly, 0.415), 0.008, "Chrome", seg=18)
    a.box((x1 + 0.0282, ly, 0.415), (0.0005, 0.002, 0.008), "Black", bevel=0, seg=1)
    z0, z1 = zm + 0.012, h - 0.002
    glass_door(a, x1 + 0.001, -w + 0.002, -0.0005, z0, z1, body, f=0.042, t=0.020, hinge=-1)
    glass_door(a, x1 + 0.001, 0.0005, w - 0.002, z0, z1, body, f=0.042, t=0.020, hinge=1)
    a.box((x1 + 0.024, 0.021, (z0 + z1) / 2), (0.006, 0.020, 0.10), "Chrome", bevel=0.0028)
    for s in (-1, 1):                                            # 标签插
        a.box((x1 + 0.0215, s * 0.225, h - 0.023), (0.002, 0.08, 0.022), "Chrome", bevel=0.0006, seg=1)
        a.picture(LINES, (x1 + 0.0232, s * 0.225, h - 0.023), 0.070, 0.015)
    lv = [zm + 0.0252, 1.150, 1.485]
    for z in lv[1:]:
        a.span(x0 + 0.006, x1 - 0.018, -w + 0.016, w - 0.016, z - 0.018, z, body, bevel=0.002)
    binder_row(a, 0.12, -w + 0.02, w - 0.02, lv[0] + 0.0005, h=0.295, fill=1.0)
    end = binder_row(a, 0.12, -w + 0.02, 0.10, lv[1] + 0.0005, h=0.295, fill=1.0)
    archive_box(a, 0.13, 0.125, lv[1] + 0.0005, 0.29, 0.22, 0.28, rot=-3)
    papers_flat(a, -0.01, 0.27, lv[1] + 0.2225)
    binder_row(a, 0.12, -w + 0.02, w - 0.02, lv[2] + 0.0005, h=0.295, fill=0.72, colors=["LacCharcoal", "PlasticGrey", "LacNavy"])
    a.hit(x0, x1 + 0.02, -w, w, 0.0, h)


def papers_flat(a, x, y, z):
    for i in range(3):
        a.box((x + a.rnd.uniform(-0.01, 0.01), y + a.rnd.uniform(-0.01, 0.01), z + 0.008 + i * 0.016), (0.22, 0.26, 0.014), a.rnd.choice(["LacYellow", "LacTaupe", "LacBlue", "Wax"]), bevel=0.002, seg=1, rot=(0, 0, a.rnd.uniform(-5, 5)))


@asset("FileCabinet_B", (0.50, 0.42, None), body="MetalGrey")
def file_cabinet_b(a, body):
    """三抽铁皮文件柜，顶上堆着文件。"""
    x0, x1, w, h = -0.25, 0.222, 0.21, 0.97
    a.span(x0 + 0.01, x1 - 0.02, -w + 0.008, w - 0.008, 0.0, 0.035, "MetalDark", bevel=0.002)
    a.span(x0, x1, -w, w, 0.035, h, body, bevel=0.004)
    n, dh = 3, (h - 0.06) / 3
    for i in range(n):
        z0 = 0.045 + i * dh
        zc = z0 + dh / 2
        a.door(x1 + 0.001, -w + 0.010, w - 0.010, z0, z0 + dh - 0.004, body, thick=0.019)
        x = x1 + 0.020
        sweep_frame(a, 0.36, dh - 0.05, [(0, 0), (0.003, 0.003), (0.008, 0.003), (0.011, 0)], body, center=(x - 0.0005, 0, zc - 0.002))
        a.tube([(x - 0.002, -0.06, zc - 0.005), (x + 0.006, -0.052, zc - 0.005), (x + 0.006, 0.052, zc - 0.005), (x - 0.002, 0.06, zc - 0.005)], None, "Chrome", flat=(0.006, 0.020), fillet=0.006)
        a.box((x + 0.001, 0, zc + 0.065), (0.003, 0.095, 0.040), "Chrome", bevel=0.001, seg=1)                              # 标签框
        a.picture(LINES, (x + 0.0028, 0, zc + 0.065), 0.082, 0.029)
    a.cyl((x1 + 0.019, w - 0.045, h - 0.055), (x1 + 0.025, w - 0.045, h - 0.055), 0.009, "Chrome", seg=20)
    a.box((x1 + 0.0252, w - 0.045, h - 0.055), (0.0005, 0.002, 0.009), "Black", bevel=0, seg=1)
    for s in (-1, 1):                                            # 侧面铆点
        for z in (0.10, 0.90):
            screw(a, (x0 + 0.03, s * w, z), "+y" if s > 0 else "-y", r=0.004)
    # 顶上：平放档案夹+散纸+订书机
    with a.at((-0.04, -0.06, h), (0, 0, 82)):
        a.box((0, 0, 0.026), (0.30, 0.26, 0.050), "LacNavy", bevel=0.003)
        a.box((0.0, 0.003, 0.026), (0.302, 0.256, 0.040), "Wax", bevel=0.001, seg=1)
    papers(a, -0.04, -0.055, h + 0.0515, 14, 6)
    with a.at((0.145, 0.125, h), (0, 0, 70)):                      # 订书机
        a.box((0, 0, 0.005), (0.13, 0.034, 0.008), "PlasticBlack", bevel=0.003)
        a.box((0.0, 0, 0.018), (0.12, 0.018, 0.010), "Chrome", bevel=0.002)
        a.box((-0.004, 0, 0.031), (0.135, 0.030, 0.018), "GlossRed", bevel=0.008, seg=3, rot=(0, -4, 0))
    a.hit(x0, x1 + 0.02, -w, w, 0.0, h)


# ------------------------------------------------------------------ 复印机
@asset("Copier", (0.68, 0.75, None))
def copier(a):
    """落地多功能一体机：四层纸盒、出纸仓、扫描台、输稿器、斜面触摸屏、侧手送盘。"""
    x0, x1, y0, y1 = -0.32, 0.27, -0.365, 0.225
    W, G, D = "PlasticWhite", "PlasticGrey", "PlasticDark"
    yc = (y0 + y1) / 2
    a.span(x0 + 0.02, x1 - 0.015, y0 + 0.01, y1 - 0.01, 0.045, 0.085, D, bevel=0.004)
    for x in (x0 + 0.07, x1 - 0.07):
        for y in (y0 + 0.07, y1 - 0.07):
            for s in (-1, 1):
                a.cyl((x, y + s * 0.004, 0.026), (x, y + s * 0.018, 0.026), 0.026, "Rubber", seg=20)
            a.box((x, y, 0.047), (0.04, 0.045, 0.012), "MetalDark", bevel=0.002)
    a.span(x0, x1, y0, y1, 0.085, 0.755, W, bevel=0.008, seg=3)
    z = 0.095
    for i, h in enumerate((0.135, 0.135, 0.105, 0.105)):          # 纸盒
        a.span(x1 - 0.002, x1 + 0.022, y0 + 0.006, y1 - 0.006, z, z + h - 0.004, W if i else W, bevel=0.005, seg=3)
        a.box((x1 + 0.0205, yc, z + h - 0.030), (0.008, 0.20, 0.026), "Black", bevel=0.002, seg=1)
        a.span(x1 + 0.010, x1 + 0.0265, yc - 0.10, yc + 0.10, z + h - 0.022, z + h - 0.016, G, bevel=0.002)
        a.box((x1 + 0.0224, y1 - 0.045, z + h / 2 - 0.008), (0.0012, 0.030, 0.045), "PlasticBlue", bevel=0.0004, seg=1)
        a.box((x1 + 0.0232, y1 - 0.045, z + h / 2 - 0.008), (0.0008, 0.020, 0.0022), "LacWhite", bevel=0, seg=1)
        for k in range(3):                                        # 余量格
            a.box((x1 + 0.0224, y0 + 0.035, z + h / 2 - 0.02 + k * 0.010), (0.001, 0.014, 0.007), "LedGreen" if k <= 2 - i % 3 else "Black", bevel=0, seg=1)
        z += h
    a.span(x1 - 0.002, x1 + 0.020, y0 + 0.006, y1 - 0.006, z + 0.001, 0.752, G, bevel=0.006, seg=3)                            # 前盖
    a.box((x1 + 0.0205, yc, 0.735), (0.003, 0.16, 0.012), "Black", bevel=0.001, seg=1)
    a.box((x1 + 0.0208, y0 + 0.09, 0.665), (0.0012, 0.09, 0.012), "Chrome", bevel=0.0004, seg=1)
    # 出纸仓：后墙+右柱，前面和左面敞开
    a.span(x0, x0 + 0.13, y0, y1, 0.753, 0.915, W, bevel=0.003)
    a.span(x0 + 0.12, x1 - 0.06, y1 - 0.13, y1, 0.753, 0.915, W, bevel=0.005)
    a.span(x0 + 0.10, x1 - 0.004, y0 + 0.004, y1 - 0.12, 0.754, 0.764, D, bevel=0.002)
    a.prism([(y0 + 0.01, 0.764), (y1 - 0.13, 0.764), (y1 - 0.13, 0.800), (y0 + 0.10, 0.776), (y0 + 0.01, 0.776)], 0.36, D, plane="yz", offset=0.03, bevel=0.003)
    with a.at((0.03, yc - 0.065, 0.796), (4.5, 0, 0)):
        a.box((0, 0, 0), (0.21, 0.297, 0.006), "Wax", bevel=0.001, seg=1)
        a.picture(LINES, (0, 0, 0.0036), 0.20, 0.285, face="+z")
    a.box((-0.05 + 0.08, y1 - 0.131, 0.885), (0.30, 0.003, 0.02), "Black", bevel=0, seg=1)
    # 扫描台
    a.span(x0, x1 + 0.012, y0, y1 + 0.005, 0.915, 0.990, W, bevel=0.010, seg=3)
    a.span(x0 + 0.004, x1 + 0.008, y0 + 0.004, y1 + 0.001, 0.989, 0.994, "Black", bevel=0, seg=1)
    # 输稿器：盖板+左高右斜托盘，夹着原稿
    a.span(x0 + 0.015, x1, y0 + 0.004, y1 - 0.004, 0.994, 1.030, W, bevel=0.008, seg=3)
    a.prism([(y0 + 0.006, 1.026), (y0 + 0.235, 1.026), (y0 + 0.215, 1.075), (y0 + 0.17, 1.105), (y0 + 0.05, 1.110), (y0 + 0.012, 1.085)], 0.50, W, plane="yz", offset=(x0 + x1) / 2 - 0.01, bevel=0.007, seg=3, smooth=45)
    a.box(((x0 + x1) / 2 - 0.01, y0 + 0.112, 1.1088), (0.30, 0.006, 0.0025), G, bevel=0.001, seg=1)
    with a.at(((x0 + x1) / 2 - 0.01, y0 + 0.355, 1.072), (14, 0, 0)):
        a.box((0, 0, 0), (0.36, 0.30, 0.008), G, bevel=0.003)
        a.box((0, 0.005, 0.009), (0.21, 0.297, 0.008), "Wax", bevel=0.001, seg=1)
        a.picture(LINES, (0, 0.005, 0.0136), 0.20, 0.285, face="+z")
        for s in (-1, 1):
            a.box((s * 0.112, -0.02, 0.013), (0.006, 0.10, 0.018), D, bevel=0.001, seg=1)
    a.box(((x0 + x1) / 2 - 0.01, y0 + 0.42, 1.052), (0.10, 0.02, 0.055), W, bevel=0.003)
    # 控制面板：前沿伸出的斜台
    with a.at((x1 + 0.035, yc + 0.02, 0.985), (0, 30, 0)):
        a.box((0, 0, 0), (0.15, 0.40, 0.030), D, bevel=0.008, seg=3)
        a.picture("Screens/desk2", (-0.002, -0.055, 0.0160), 0.20, 0.118, face="+z")
        a.box((-0.002, -0.055, 0.0146), (0.126, 0.232, 0.0015), "GlossBlack", bevel=0.0004, seg=1)
        for r in range(4):
            for c in range(3):
                a.box((-0.042 + r * 0.022, 0.090 + c * 0.022, 0.0165), (0.014, 0.016, 0.005), "PlasticGrey", bevel=0.0018, seg=1)
        a.cyl((0.040, 0.168, 0.014), (0.040, 0.168, 0.0195), 0.013, "PlasticGreen", seg=24)
        a.cyl((0.005, 0.168, 0.014), (0.005, 0.168, 0.0185), 0.009, "PlasticRed", seg=20)
        a.sphere((-0.045, 0.168, 0.0155), 0.003, "LedGreen", seg=8)
    a.box((x1 + 0.0, yc + 0.02, 0.950), (0.06, 0.30, 0.04), W, bevel=0.008)
    # 右侧：手送纸盘、检修门
    a.span(x0 + 0.10, x1 - 0.05, y1 - 0.002, y1 + 0.010, 0.20, 0.70, W, bevel=0.004)
    with a.at((-0.03, y1 + 0.010, 0.565), (24, 0, 0)):
        a.box((0, 0.062, 0), (0.32, 0.135, 0.008), G, bevel=0.003)
        a.box((0, 0.068, 0.007), (0.21, 0.122, 0.005), "Wax", bevel=0.0008, seg=1)
        for s in (-1, 1):
            a.box((s * 0.113, 0.055, 0.012), (0.008, 0.07, 0.016), D, bevel=0.001, seg=1)
    a.box((-0.03, y1 + 0.011, 0.60), (0.30, 0.003, 0.018), "Black", bevel=0, seg=1)
    for k in range(8):                                            # 左侧散热
        a.box((-0.12, y0 - 0.0002, 0.60 + k * 0.014), (0.22, 0.0012, 0.006), "Black", bevel=0, seg=1)
    a.picture(BARCODE, (-0.1, y0 - 0.0008, 0.48), 0.09, 0.05, face="-y")
    a.tube([(x0 + 0.003, y0 + 0.08, 0.20), (x0 - 0.014, y0 + 0.08, 0.19), (x0 - 0.016, y0 + 0.09, 0.012), (x0 - 0.014, y0 + 0.22, 0.006)], 0.004, "PlasticBlack", seg=8, fillet=0.03)
    a.box((x0 - 0.002, y0 + 0.08, 0.205), (0.010, 0.035, 0.030), "PlasticBlack", bevel=0.003)
    a.span(x0 - 0.003, x0 + 0.002, y0 + 0.03, y1 - 0.03, 0.26, 0.73, W, bevel=0.002)                                          # 背板
    for k in range(12):
        a.box((x0 - 0.0032, yc + 0.10, 0.50 + k * 0.014), (0.0012, 0.24, 0.006), "Black", bevel=0, seg=1)
    for y in (y0 + 0.05, y1 - 0.05):
        for q in (0.28, 0.71):
            screw(a, (x0 - 0.003, y, q), "-x")
    a.picture(BARCODE, (x0 - 0.0038, yc - 0.14, 0.40), 0.12, 0.06, face="-x")
    a.hit(x0, x1 + 0.02, y0, y1, 0.0, 0.99)
    a.hit(x0 + 0.02, x1, y0, y1, 0.99, 1.10)
    a.hit(x0 + 0.12, x1 - 0.08, y1, y1 + 0.13, 0.56, 0.64)


# ------------------------------------------------------------------ 白板
@asset("Whiteboard", (0.60, 1.80, None))
def whiteboard(a):
    """移动白板：可翻转板面、笔托、H形钢架、带刹脚轮。"""
    zc, H, W = 1.28, 1.08, 1.66
    for s in (-1, 1):
        y = s * 0.880
        a.box((0, y, 0.96), (0.040, 0.026, 1.72), "Alu", bevel=0.005, grain="z", seg=3)
        a.box((0, y, 1.8225), (0.044, 0.030, 0.008), "PlasticDark", bevel=0.002)
        a.tube([(-0.285, y, 0.090), (-0.16, y, 0.112), (0.16, y, 0.112), (0.285, y, 0.090)], None, "Alu", flat=(0.034, 0.040), fillet=0.08)
        a.cyl((0, y - s * 0.013, zc), (0, y - s * 0.050, zc), 0.010, "Steel", seg=16)                                           # 翻转轴和旋钮
        a.cyl((0, y + s * 0.012, zc), (0, y + s * 0.020, zc), 0.024, "PlasticBlack", seg=6, bevel=0.003)
        for x in (-0.268, 0.268):
            a.rod((x, y, 0.05), (x, y, 0.085), 0.006, "Steel")
            ang = 35 if x > 0 else 120
            with a.at((x, y, 0), (0, 0, ang)):
                for q in (-1, 1):
                    a.cyl((0.012, q * 0.004, 0.030), (0.012, q * 0.015, 0.030), 0.030, "RubberGrey", seg=22, bevel=0.004)
                a.box((0.004, 0, 0.056), (0.036, 0.034, 0.010), "MetalDark", bevel=0.003)
                a.box((0.034, 0, 0.052), (0.022, 0.018, 0.005), "PlasticRed", bevel=0.0015, rot=(0, 18, 0))
    a.box((0, 0, 0.30), (0.030, 1.735, 0.045), "Alu", bevel=0.005, grain="y")
    with a.at((0, 0, zc), (0, -3, 0)):
        a.box((0, 0, 0), (0.018, W - 0.02, H - 0.02), "GlossWhite", bevel=0.001)
        sweep_frame(a, W, H, [(0, -0.014), (0, 0.014), (0.003, 0.017), (0.016, 0.017), (0.019, 0.014), (0.019, 0.0090), (0.019, -0.0095), (0.016, -0.016), (0.003, -0.016)], "Alu")
        a.picture("Posters/whiteboard", (0.0097, 0, 0), W - 0.04, H - 0.04)
        for sy in (-1, 1):
            for sz in (-1, 1):
                a.box((0, sy * (W / 2 - 0.012), sz * (H / 2 - 0.012)), (0.040, 0.040, 0.040), "PlasticDark", bevel=0.008, seg=3)
        z = -H / 2
        a.prism([(0.012, z + 0.002), (0.075, z - 0.012), (0.082, z + 0.004), (0.078, z + 0.005), (0.072, z - 0.006), (0.012, z + 0.008)], 0.70, "Alu", plane="xz", offset=0.15, bevel=0)            # 笔托
        for i, m in enumerate(("GlossBlack", "GlossRed", "GlossBlue", "GlossGreen")):
            y = -0.10 + i * 0.145
            a.cyl((0.048, y, z + 0.0115), (0.048, y + 0.095, z + 0.0115), 0.0085, "LacWhite", seg=14)
            a.cyl((0.048, y + 0.093, z + 0.0115), (0.048, y + 0.128, z + 0.0115), 0.0094, m, seg=14)
        a.box((0.046, -0.15, z + 0.016), (0.045, 0.085, 0.022), "PlasticBlue", bevel=0.004)                                       # 板擦
        a.box((0.046, -0.15, z + 0.0035), (0.043, 0.083, 0.006), "CarpetDark", bevel=0.001)
        for y, zz, m in ((-0.42, -0.36, "GlossRed"), (0.70, 0.40, "GlossYellow"), (-0.36, -0.40, "GlossBlue")):                       # 磁扣
            a.cyl((0.0095, y, zz), (0.0175, y, zz), 0.014, m, seg=22, bevel=0.003)
        with a.at((0.0112, 0.70, 0.30), (-3, 0, 0)):
            a.picture(CHART, (0, 0, 0), 0.20, 0.16)
            a.picture("Books/paper", (0.001, -0.005, -0.21), 0.15, 0.21)
            a.cyl((0.0, 0.0, -0.12), (0.008, 0.0, -0.12), 0.012, "GlossGreen", seg=20, bevel=0.002)
    a.hit(-0.03, 0.03, -0.83, 0.83, zc - H / 2, zc + H / 2)
    for s in (-1, 1):
        a.hit(-0.025, 0.025, s * 0.88 - 0.02, s * 0.88 + 0.02, 0.13, 1.82)
        a.hit(-0.30, 0.30, s * 0.88 - 0.025, s * 0.88 + 0.025, 0.0, 0.13)


# ------------------------------------------------------------------ 会议桌
@asset("MeetingTable", (1.20, 2.80, None), top="Walnut", base="MetalBlack")
def meeting_table(a, top, base):
    """船形桌面、中间黑色走线带和翻盖插座，两座板式脚，桌上开着会。"""
    L, B, z = 1.40, 0.60, 0.755

    def outline(inset):                                          # 两长边微鼓
        pts, n = [], 20
        ex = 0.50
        for i in range(n + 1):
            t = -1 + 2 * i / n
            pts.append((B - (B - ex) * t * t - inset, t * (L - inset)))
        return pts + [(-x, -y) for x, y in pts]
    a.prism(outline(0.0), 0.012, top, plane="xy", offset=z - 0.006, bevel=0.003, grain="y", smooth=40)
    a.prism(outline(0.006), 0.010, "PlasticBlack", plane="xy", offset=z - 0.017, bevel=0.001, smooth=40)
    a.prism(outline(0.0), 0.016, top, plane="xy", offset=z - 0.030, bevel=0.003, grain="y", smooth=40)
    a.box((0, 0, z + 0.0004), (0.15, 1.66, 0.0012), "LeatherBlack", bevel=0.0004, seg=1)                                        # 皮革走线带
    for y in (-0.52, 0.52):                                      # 翻盖线盒：一开一合
        a.box((0, y, z + 0.0018), (0.125, 0.30, 0.0035), "Alu", bevel=0.001)
        a.box((0, y, z + 0.0038), (0.108, 0.280, 0.0012), "Black", bevel=0, seg=1)
        if y < 0:
            for i, m in enumerate(("PlasticWhite", "PlasticWhite", "PlasticBlue")):
                a.box((0.005, y - 0.085 + i * 0.085, z + 0.006), (0.060, 0.070, 0.004), "PlasticDark", bevel=0.001)
                if i < 2:
                    for q in (-0.012, 0.012):
                        a.box((0.005, y - 0.085 + i * 0.085 + q, z + 0.0082), (0.014, 0.004, 0.0008), "Black", bevel=0, seg=1)
                    a.box((0.018, y - 0.085 + i * 0.085, z + 0.0082), (0.004, 0.012, 0.0008), "Black", bevel=0, seg=1)
                else:
                    for q in (-0.018, 0.018):
                        a.box((0.005, y + 0.085 + q, z + 0.0082), (0.012, 0.016, 0.0008), m, bevel=0, seg=1)
            with a.at((-0.056, y, z + 0.004), (0, 14, 0)):
                a.box((0, 0, 0.055), (0.004, 0.282, 0.110), "Alu", bevel=0.0015, grain="y")
        else:
            a.box((0, y, z + 0.0050), (0.110, 0.282, 0.003), "Alu", bevel=0.001, grain="y")
            a.box((0.045, y, z + 0.0066), (0.010, 0.05, 0.0008), "Black", bevel=0, seg=1)
    for s in (-1, 1):                                            # 脚：木板脚+钢踢脚+顶托
        y = s * 0.82
        a.box((0, y, 0.370), (0.62, 0.075, 0.690), top, bevel=0.004, grain="z")
        a.box((0, y, 0.030), (0.72, 0.150, 0.026), base, bevel=0.006, seg=3)
        a.box((0, y, 0.006), (0.66, 0.11, 0.012), "Rubber", bevel=0.002)
        a.box((0, y, 0.7115), (0.74, 0.16, 0.010), base, bevel=0.002)
        for x in (-0.3145, 0.3145):
            a.box((x, y, 0.378), (0.010, 0.077, 0.666), base, bevel=0.002)
    a.box((0, 0, 0.60), (0.030, 1.56, 0.20), top, bevel=0.003, grain="y")                                                       # 中间连板和线槽
    a.box((0, 0, 0.685), (0.20, 1.56, 0.045), base, bevel=0.003)
    a.tube([(0.03, -0.52, 0.66), (0.10, -0.55, 0.45), (0.08, -0.60, 0.10), (0.16, -0.50, 0.012), (0.20, -0.44, 0.016)], 0.005, "PlasticBlack", seg=8, fillet=0.1)
    a.box((0.225, -0.405, 0.010), (0.11, 0.11, 0.020), "Alu", bevel=0.004)                                                       # 地插
    a.box((0.225, -0.405, 0.0205), (0.07, 0.07, 0.001), "PlasticDark", bevel=0, seg=1)
    # 桌上
    zt = z + 0.0002
    laptop(a, 0.33, -0.72, zt, 3)
    laptop(a, -0.33, -0.10, zt, 176)
    laptop(a, 0.34, 0.62, zt, -6)
    a.tube([(0.23, -0.60, zt + 0.006), (0.14, -0.56, zt + 0.004), (0.06, -0.53, zt + 0.010), (0.015, -0.52, zt + 0.012)], 0.0025, "PlasticWhite", seg=6, fillet=0.05)
    papers(a, 0.36, -0.10, zt, 5, 5)
    papers(a, -0.34, 0.62, zt, 8, 186, tile=CHART)
    papers(a, -0.33, -0.75, zt, 4, 172)
    mug(a, 0.24, -0.42, zt, "Ceramic")
    mug(a, -0.22, 0.28, zt, "Ceramic")
    mug(a, 0.22, 0.28, zt, "GlossBlue")
    for x, y in ((-0.18, -0.52), (0.17, 0.90), (-0.15, 0.88)):
        water_bottle(a, x, y, zt)
    for x, y, r in ((0.36, -0.10, 25), (-0.34, 0.62, 200), (-0.33, -0.75, 150)):
        with a.at((x, y, zt + 0.0125), (0, 0, r)):
            a.cyl((-0.065, 0.03, 0), (0.065, 0.03, 0), 0.0045, "GlossBlack", seg=10)
            a.cyl((0.065, 0.03, 0), (0.078, 0.03, 0), 0.0035, "Chrome", r2=0.001, seg=10)
    a.lathe([(0, 0), (0.055, 0), (0.060, 0.006), (0.052, 0.030), (0.030, 0.040), (0, 0.042)], "PlasticBlack", seg=36, center=(0, 0.0, z + 0.001), smooth=50)     # 会议话机
    a.lathe([(0.030, 0.0405), (0.030, 0.0425), (0.026, 0.0425), (0.026, 0.0410)], "LedGreen", seg=28, center=(0, 0, z + 0.001))
    a.hit(-0.58, 0.58, -L, L, 0.71, 0.76)
    for s in (-1, 1):
        a.hit(-0.33, 0.33, s * 0.82 - 0.06, s * 0.82 + 0.06, 0.0, 0.71)
    a.hit(-0.03, 0.03, -0.76, 0.76, 0.50, 0.71)


# ------------------------------------------------------------------ 讲台
@asset("Podium", (0.55, 0.75, None), wood="Cherry", dark="WalnutDark")
def podium(a, wood, dark):
    """演讲台：正面+X朝听众，-X是演讲者一侧(开敞的搁架)，台面向演讲者倾斜。"""
    a.span(-0.262, 0.262, -0.355, 0.355, 0.0, 0.07, dark, bevel=0.006)
    a.span(-0.250, 0.250, -0.340, 0.340, 0.07, 0.085, "Brass", bevel=0.003)
    side = [(-0.225, 0.085), (0.205, 0.085), (0.205, 1.098), (-0.225, 0.970)]
    for s in (-1, 1):
        a.prism(side, 0.026, wood, plane="xz", offset=s * 0.312, bevel=0.003, grain="z")
        a.prism([(-0.150, 0.17), (0.140, 0.17), (0.140, 0.98), (-0.150, 0.89)], 0.006, dark, plane="xz", offset=s * 0.3265, bevel=0.0025, grain="z")     # 侧面嵌板
    a.span(0.170, 0.2045, -0.300, 0.300, 0.085, 1.094, wood, bevel=0.002, grain="z")
    # 正面：中央竖条板+两侧框+金属字牌底板
    for s in (-1, 1):
        a.span(0.204, 0.232, *sorted((s * 0.325, s * 0.235)), 0.085, 1.104, dark, bevel=0.004, grain="z")
    a.span(0.204, 0.232, -0.235, 0.235, 0.985, 1.104, dark, bevel=0.004, grain="y")
    a.span(0.204, 0.232, -0.235, 0.235, 0.085, 0.165, dark, bevel=0.004, grain="y")
    n = 15
    for i in range(n):
        a.box((0.212, -0.235 + 0.47 * (i + 0.5) / n, 0.575), (0.016, 0.0215, 0.82), wood, bevel=0.003, grain="z")
    a.box((0.224, 0, 0.665), (0.010, 0.26, 0.26), dark, bevel=0.004)
    sweep_frame(a, 0.262, 0.262, [(0, 0), (0, 0.007), (0.004, 0.009), (0.010, 0.009), (0.013, 0.006), (0.013, 0)], "Brass", center=(0.2235, 0, 0.665))
    for k in range(5):                                           # 抽象的麦穗/山形徽饰，不是文字
        h = 0.05 + 0.035 * (2 - abs(k - 2))
        a.prism([(-0.011, 0), (0.011, 0), (0.011, h - 0.011), (0, h), (-0.011, h - 0.011)], 0.005, "Brass", plane="yz", offset=0.2310, bevel=0.0015, loc=(0, (k - 2) * 0.030, 0.605))
    a.box((0.2310, 0, 0.590), (0.005, 0.165, 0.006), "Brass", bevel=0.0015)
    # 台面
    tilt = math.degrees(math.atan2(0.12, 0.385))
    with a.at((-0.020, 0, 1.052), (0, -tilt, 0)):
        a.box((0, 0, 0), (0.50, 0.75, 0.028), dark, bevel=0.007, seg=3, grain="y")
        a.box((-0.005, 0, 0.0145), (0.40, 0.62, 0.002), "LeatherGreen", bevel=0.0006)
        a.box((-0.232, 0, 0.022), (0.016, 0.64, 0.018), dark, bevel=0.004, grain="y")                                          # 挡书条
        with a.at((-0.02, -0.10, 0.0162), (0, 0, 180)):
            papers(a, 0.0, 0.0, 0.0, 4, 2)
        with a.at((-0.02, 0.16, 0.0162), (0, 0, 176)):
            papers(a, 0.0, 0.0, 0.0, 2, 3, tile=CHART)
        a.cyl((-0.10, 0.295, 0.0205), (0.03, 0.300, 0.0205), 0.0048, "GlossBlack", seg=12)
        # 鹅颈话筒
        a.lathe([(0, 0), (0.030, 0), (0.030, 0.006), (0.020, 0.012), (0.012, 0.030), (0, 0.030)], "MetalBlack", seg=28, center=(0.205, 0.0, 0.014), smooth=50)
    a.tube([(0.168, 0, 1.10), (0.160, 0, 1.22), (0.10, 0, 1.315), (0.035, 0, 1.325)], 0.0045, "Steel", seg=10, fillet=0.09)
    for k in range(3):
        a.lathe([(0.0052, 0), (0.0062, 0.001), (0.0062, 0.03), (0.0052, 0.031)], "MetalBlack", seg=12, matrix=frame((0.167 - 0.002 * k, 0, 1.118 + k * 0.034), (-0.05, 0, 1)))
    a.cyl((0.050, 0, 1.324), (0.020, 0, 1.326), 0.0075, "MetalBlack", seg=16)
    a.lathe([(0, 0), (0.012, 0.0), (0.0165, 0.012), (0.0165, 0.034), (0.011, 0.046), (0, 0.049)], "Rubber", seg=20, matrix=frame((0.024, 0, 1.3255), (-1, 0, 0.03)), smooth=80)
    a.sphere((0.050, 0, 1.3325), 0.0025, "LedRed", seg=8)
    # 演讲者一侧的搁架
    for z in (0.36, 0.66):
        a.span(-0.205, 0.172, -0.300, 0.300, z, z + 0.020, wood, bevel=0.002, grain="y")
    a.span(-0.215, 0.172, -0.300, 0.300, 0.085, 0.105, wood, bevel=0.002, grain="y")
    a.box((-0.02, 0.10, 0.725), (0.26, 0.24, 0.088), "MetalBlack", bevel=0.004)                                               # 功放
    a.picture(LED_ROW, (-0.1508, 0.10, 0.745), 0.16, 0.018, face="-x")
    for i in range(3):
        a.cyl((-0.150, 0.03 + i * 0.07, 0.708), (-0.162, 0.03 + i * 0.07, 0.708), 0.012, "Steel", seg=20)
    book_stack(a, -0.06, -0.16, 0.6805, 3, 85)
    water_bottle(a, -0.12, -0.20, 0.3805)
    a.hit(-0.262, 0.262, -0.355, 0.355, 0.0, 0.085)
    a.hit(-0.225, 0.232, -0.325, 0.325, 0.085, 0.95)
    a.hit(-0.26, 0.22, -0.375, 0.375, 1.025, 1.080, rot=(0, -tilt, 0))


# ------------------------------------------------------------------ 投影幕
@asset("ProjectorScreen", (0.12, 3.00, None))
def projector_screen(a):
    """壁挂电动幕：铝壳体、黑边白幕、配重杆，正投着本周计划。"""
    a.wall, a.ground = True, False
    a.no_hit()
    H, W = 2.30, 2.96
    shell = [(-0.055, 2.175), (-0.055, 2.295), (0.030, 2.295), (0.052, 2.280), (0.060, 2.250), (0.060, 2.215), (0.050, 2.185), (0.030, 2.175)]
    a.prism(shell, W - 0.05, "MetalWhite", plane="xz", bevel=0.001, grain="y", smooth=50)
    for s in (-1, 1):                                            # 端盖、墙码
        a.prism([(x * 1.0, z) for x, z in shell], 0.026, "PlasticWhite", plane="xz", offset=s * (W / 2 - 0.012), bevel=0.006, seg=3, smooth=50)
        a.box((-0.054, s * 1.10, 2.297), (0.012, 0.06, 0.028), "Steel", bevel=0.002)
        screw(a, (0.0595, s * (W / 2 - 0.012), 2.232), "+x", r=0.005)
        a.box((-0.02, s * (W / 2 + 0.008), 2.235), (0.035, 0.022, 0.05), "PlasticGrey", bevel=0.004)
    a.box((0.012, 0, 2.1745), (0.020, 2.82, 0.003), "Black", bevel=0, seg=1)                                                    # 出幕缝
    x = 0.012
    zb, zt = 0.045, 2.176
    a.span(x - 0.0012, x + 0.0004, -1.40, 1.40, zb, zt, "Black", bevel=0, seg=1)
    iw = 2.64
    ih = 1.72
    zc = zb + 0.07 + ih / 2
    a.box((x + 0.0012, 0, zc), (0.0012, iw + 0.02, ih + 0.02), "LacWhite", bevel=0, seg=1)
    a.picture("Posters/whiteboard", (x + 0.0024, 0, zc), iw, ih)
    a.span(x - 0.010, x + 0.012, -1.42, 1.42, 0.010, 0.046, "Alu", bevel=0.006, seg=3)                                          # 配重杆
    for s in (-1, 1):
        a.cyl((x, s * 1.42, 0.028), (x, s * 1.436, 0.028), 0.017, "PlasticBlack", seg=20)
        a.tube([(x, s * 1.428, 0.040), (x, s * 1.428, 2.176)], 0.0022, "Steel", seg=6)                                           # 张力线
    a.box((x + 0.002, 0, 0.004), (0.010, 0.05, 0.012), "PlasticBlack", bevel=0.002)
    a.tube([(-0.045, -1.46, 2.20), (-0.052, -1.472, 2.0), (-0.052, -1.472, 1.35)], 0.0035, "PlasticWhite", seg=8, fillet=0.05)     # 电源线到墙控
    a.box((-0.047, -1.458, 1.30), (0.018, 0.060, 0.11), "PlasticWhite", bevel=0.004)
    for k, m in enumerate(("PlasticGrey", "PlasticBlue", "PlasticGrey")):
        a.box((-0.037, -1.458, 1.330 - k * 0.030), (0.004, 0.030, 0.018), m, bevel=0.0015, seg=1)


# ------------------------------------------------------------------ 前台
@asset("ReceptionDesk", (0.85, 2.40, None), stone="Marble", wood="Walnut")
def reception_desk(a, stone, wood):
    """前台：石材高台面和一侧落地石板，竖木条正面，灯带，里侧低工作台。"""
    W, x1 = 1.20, 0.425
    a.span(-0.20, 0.335, -W + 0.03, W - 0.03, 0.0, 0.08, "SteelDark", bevel=0.003, grain="y")                                     # 内收踢脚
    a.span(0.320, 0.345, -W + 0.05, W - 0.07, 0.08, 1.020, "LacCharcoal", bevel=0.001)
    a.box((0.338, 0, 0.072), (0.010, 2 * W - 0.12, 0.010), "LightPanel", bevel=0.002)                                            # 踢脚灯带
    # 左侧落地石板+石台面
    a.span(-0.425, x1, -W, -W + 0.05, 0.0, 1.052, stone, bevel=0.004, grain="z")
    a.span(0.075, x1, -W, W, 1.052, 1.100, stone, bevel=0.005, grain="y")
    a.box((0.385, 0.02, 1.047), (0.016, 2 * W - 0.14, 0.008), "LightPanel", bevel=0.002)
    # 正面：竖木条，右段嵌一块石
    n, y0, y1 = 46, -W + 0.055, W - 0.62
    for i in range(n):
        y = y0 + (y1 - y0) * (i + 0.5) / n
        a.box((0.358, y, 0.555), (0.030, (y1 - y0) / n * 0.62, 0.945), wood, bevel=0.003, grain="z")
    a.span(0.345, 0.372, y1 + 0.004, W - 0.012, 0.085, 1.028, stone, bevel=0.003, grain="z")
    a.span(0.345, 0.378, y1 - 0.004, y1 + 0.004, 0.085, 1.028, "Brass", bevel=0.001)
    # 石上的黄铜圆徽(无字)
    cy = (y1 + W) / 2
    for r, t in ((0.15, 0.006), (0.115, 0.003)):
        a.tube([(0.376, cy + r * math.cos(q), 0.60 + r * math.sin(q)) for q in [2 * math.pi * i / 56 for i in range(56)]], t, "Brass", seg=8, closed=True)
    for k in range(5):
        h = 0.06 + 0.04 * (2 - abs(k - 2))
        a.box((0.375, cy + (k - 2) * 0.032, 0.53 + h / 2), (0.008, 0.016, h), "Brass", bevel=0.002)
    # 右端：木侧板
    a.span(-0.425, 0.345, W - 0.035, W, 0.0, 1.052, wood, bevel=0.003, grain="z")
    # 里侧低台和柜
    a.span(-0.425, 0.320, -W + 0.05, W - 0.035, 0.715, 0.745, "OakPale", bevel=0.003, grain="y")
    a.span(0.09, 0.320, -W + 0.05, W - 0.035, 0.94, 0.955, wood, bevel=0.002, grain="y")                                          # 台面下的搁板
    for s, (p, q) in ((1, (W - 0.50, W - 0.037)), (-1, (-W + 0.052, -W + 0.50))):
        a.span(-0.385, 0.320, p, q, 0.06, 0.715, "LacCharcoal", bevel=0.002)
        with a.at((0, 0, 0), (0, 0, 180)):
            for k in range(3):
                a.door(0.3855, -q, -p, 0.065 + k * 0.216, 0.279 + k * 0.216, wood, handle="bar", hmat="Brass")
    # 台里的东西：显示器(朝-X)、键盘、电话、文件
    with a.at((0.03, -0.12, 0.745), (0, 0, 180)):
        monitor(a, -0.06, 0, 0, "Screens/desk2", w=0.52, rot=0)
        keyboard(a, 0.22, 0.0, 0, 0)
        mouse(a, 0.24, 0.30, 0)
    with a.at((-0.14, 0.50, 0.745), (0, 0, 170)):
        desk_phone(a, 0, 0, 0)
    with a.at((-0.16, -0.78, 0.745), (0, 0, 175)):
        papers(a, 0, 0, 0, 12, 0)
    with a.at((0.0, 0, 0), (0, 0, 180)):
        for i, c in enumerate(("LacNavy", "LacRed", "LacNavy", "LacGreen")):
            binder(a, -0.06, -1.10 + i * 0.062, 0.7455, 0.060, 0.180, 0.22, c)
    # 高台上：花、宣传单架、笔、铃
    vase(a, 0.245, 0.86, 1.10, "Ceramic", h=0.22, flowers=11, flower="FlowerWhite")
    a.prism([(0.16, 1.10), (0.27, 1.10), (0.27, 1.104), (0.205, 1.118), (0.165, 1.31), (0.160, 1.31)], 0.20, "Glass", plane="xz", offset=-0.86, bevel=0.0005)
    with a.at((0.203, -0.86, 1.205), (0, -11.5, 0)):
        for i in range(3):
            a.box((-0.003 + i * 0.0025, (i - 1) * 0.006, 0), (0.002, 0.15, 0.19), "Wax", bevel=0, seg=1)
        a.picture("Posters/art1", (0.0055, 0.006, 0), 0.148, 0.188)
    a.lathe([(0, 0), (0.042, 0), (0.042, 0.008), (0.034, 0.012), (0.033, 0.018), (0.026, 0.034), (0.012, 0.043), (0, 0.045)], "Brass", seg=36, center=(0.27, 0.30, 1.10), smooth=50)
    a.cyl((0.27, 0.30, 1.143), (0.27, 0.30, 1.152), 0.005, "Chrome", seg=12)
    with a.at((0.26, -0.28, 1.10), (0, 0, -6)):                     # 登记簿
        a.box((0, 0, 0.006), (0.21, 0.30, 0.010), "LeatherBrown", bevel=0.003)
        for s in (-1, 1):
            a.box((0, s * 0.071, 0.0135), (0.195, 0.138, 0.006), "Wax", bevel=0.002, seg=1)
            a.picture(LINES, (0, s * 0.071, 0.0170), 0.12, 0.18, face="+z")
        a.cyl((-0.04, 0.02, 0.0215), (0.07, 0.075, 0.0215), 0.0045, "GlossBlack", seg=12)
    a.hit(0.075, x1, -W, W, 0.0, 1.10)
    a.hit(-0.425, 0.075, -W, W, 0.70, 0.75)
    a.hit(-0.425, 0.075, -W, -W + 0.50, 0.0, 0.70)
    a.hit(-0.425, 0.075, W - 0.50, W, 0.0, 0.70)


# ------------------------------------------------------------------ 机柜
@asset("ServerRack", (0.80, 0.60, 1.95))
def server_rack(a):
    """42U机柜：玻璃前门，里面配线架、交换机、服务器、存储、UPS，彩色跳线。"""
    x0, x1, w, h = -0.40, 0.375, 0.30, 1.95
    B = "MetalBlack"
    for x in (x0 + 0.08, x1 - 0.08):
        for s in (-1, 1):
            a.cyl((x, s * 0.24, 0), (x, s * 0.24, 0.016), 0.024, "Rubber", seg=18)
            a.rod((x, s * 0.24, 0.014), (x, s * 0.24, 0.05), 0.008, "Steel")
    for x in (x0 + 0.17, x1 - 0.17):
        for s in (-1, 1):
            a.cyl((x, s * 0.23 - 0.012, 0.024), (x, s * 0.23 + 0.012, 0.024), 0.024, "PlasticDark", seg=18)
    a.span(x0, x1, -w, w, 0.045, 0.085, B, bevel=0.004)
    a.span(x0, x1, -w, w, h - 0.045, h, B, bevel=0.006)
    for s in (-1, 1):                                            # 侧板(带凹筋和快拆扣)
        a.span(x0 + 0.02, x1 - 0.03, *sorted((s * (w - 0.002), s * (w - 0.010))), 0.085, h - 0.045, B, bevel=0.001)
        for k in range(2):
            zc = 0.54 + k * 0.90
            with a.at((0, s * (w - 0.0024), zc), (0, 0, 90 * s)):
                sweep_frame(a, 0.60, 0.80, [(0, 0), (0.004, 0.0022), (0.012, 0.0022), (0.016, 0)], B)
            a.box((0.0, s * (w - 0.0015), zc + 0.34), (0.06, 0.003, 0.018), "PlasticDark", bevel=0.001, seg=1)
        for k in range(10):
            a.box((-0.02, s * (w - 0.0016), h - 0.20 + k * 0.011), (0.30, 0.0012, 0.005), "Black", bevel=0, seg=1)
        for x in (x0 + 0.012, x1 - 0.020):
            a.box((x, s * (w - 0.018), h / 2 + 0.02), (0.030, 0.036, h - 0.13), B, bevel=0.004)
        a.box((x1 - 0.075, s * (w - 0.060), h / 2 + 0.02), (0.010, 0.030, h - 0.13), "Galvanized", bevel=0.001)                   # 方孔条
        for k in range(42):
            a.box((x1 - 0.0698, s * (w - 0.055), 0.105 + k * 0.0425), (0.001, 0.009, 0.009), "Black", bevel=0, seg=1)
    a.span(x0, x0 + 0.010, -w + 0.02, w - 0.02, 0.085, h - 0.045, "GrilleDark", bevel=0.001, uvscale=1.5)
    for i in range(2):                                           # 顶部风扇
        for j in range(2):
            c = (-0.12 + i * 0.24, -0.12 + j * 0.24, h - 0.001)
            for r in (0.030, 0.046, 0.062, 0.078):
                a.tube([(c[0] + r * math.cos(t), c[1] + r * math.sin(t), c[2] + 0.002) for t in [2 * math.pi * q / 28 for q in range(28)]], 0.0015, "Steel", seg=5, closed=True)
            a.cyl((c[0], c[1], h - 0.004), (c[0], c[1], h + 0.0007), 0.083, "Black", seg=32, bevel=0)
            for t in (0.4, 0.4 + math.pi / 2):
                a.rod((c[0] - 0.08 * math.cos(t), c[1] - 0.08 * math.sin(t), h + 0.0015), (c[0] + 0.08 * math.cos(t), c[1] + 0.08 * math.sin(t), h + 0.0015), 0.0016, "Steel", seg=5)
    # 设备
    U, xf, hw = 0.0445, x1 - 0.068, 0.222
    z = 0.095

    def unit(n, mat, deep=0.55):
        nonlocal z
        zz = z
        a.span(xf - deep, xf, -hw, hw, zz + 0.001, zz + n * U - 0.001, mat, bevel=0.0015, seg=1)
        for s in (-1, 1):
            a.span(xf - 0.002, xf + 0.003, *sorted((s * hw, s * (hw + 0.018))), zz + 0.002, zz + n * U - 0.002, mat, bevel=0.0008, seg=1)
            for k in ([0.5] if n == 1 else [0.25, n - 0.25]):
                a.sphere((xf + 0.003, s * (hw + 0.010), zz + k * U), 0.0035, "Steel", seg=8, scale=(0.5, 1, 1))
        z += n * U
        return zz
    zz = unit(4, "PlasticDark")                                  # UPS
    a.box((xf + 0.002, 0.0, zz + 0.115), (0.004, 0.13, 0.065), "GlossBlack", bevel=0.001)
    a.picture("Screens/hmi", (xf + 0.0046, 0, zz + 0.115), 0.115, 0.055)
    for k in range(9):
        a.box((xf + 0.0005, -0.14, zz + 0.03 + k * 0.014), (0.0015, 0.12, 0.007), "Black", bevel=0, seg=1)
        a.box((xf + 0.0005, 0.14, zz + 0.03 + k * 0.014), (0.0015, 0.12, 0.007), "Black", bevel=0, seg=1)
    z += U * 0.6
    for q in range(2):                                           # 存储：24盘位
        zz = unit(2, "MetalGrey")
        for i in range(12):
            y = -hw + 0.012 + (2 * hw - 0.024) * (i + 0.5) / 12
            a.box((xf + 0.003, y, zz + U), (0.006, 0.0325, 2 * U - 0.012), "PlasticDark", bevel=0.001, seg=1)
            a.box((xf + 0.0065, y, zz + U - 0.010), (0.002, 0.018, 0.045), "GrilleDark", bevel=0, seg=1, uvscale=4)
            a.box((xf + 0.0064, y + 0.009, zz + 2 * U - 0.014), (0.0012, 0.004, 0.003), "LedGreen" if a.rnd.random() < 0.85 else "LedRed", bevel=0, seg=1)
    z += U * 0.3
    for q in range(7):                                           # 1U/2U服务器
        n = 2 if q in (1, 4) else 1
        zz = unit(n, "MetalDark" if q % 3 else "MetalGrey")
        a.box((xf + 0.002, 0.01, zz + n * U / 2), (0.005, 0.30, n * U - 0.010), "GrilleDark", bevel=0.001, seg=1, uvscale=3)
        a.picture(LED_ROW, (xf + 0.0012, hw - 0.030, zz + n * U / 2), 0.045, 0.014)
        a.box((xf + 0.0015, -hw + 0.030, zz + n * U / 2), (0.002, 0.034, 0.014), "PlasticBlue", bevel=0.0005, seg=1)
        a.sphere((xf + 0.0015, -hw + 0.055, zz + n * U / 2), 0.003, "LedGreen", seg=8)
        for s in (-1, 1):
            a.tube([(xf, s * (hw + 0.007), zz + 0.010), (xf + 0.016, s * (hw + 0.007), zz + 0.010), (xf + 0.016, s * (hw + 0.007), zz + n * U - 0.010), (xf, s * (hw + 0.007), zz + n * U - 0.010)], 0.0022, "Steel", seg=6, fillet=0.004)
    z += U * 0.5
    ports = []
    for q in range(3):                                           # 交换机+配线架交替
        for kind in ("patch", "switch"):
            zz = unit(1, "MetalBlack" if kind == "patch" else "MetalTeal", deep=0.10 if kind == "patch" else 0.35)
            row = []
            for i in range(24):
                y = -hw + 0.030 + i * 0.0158 + (i // 6) * 0.004
                a.box((xf + 0.0005, y, zz + U / 2), (0.003, 0.0125, 0.012), "Black", bevel=0, seg=1)
                if kind == "switch":
                    a.box((xf + 0.001, y, zz + U / 2 + 0.011), (0.001, 0.004, 0.0024), "LedGreen" if a.rnd.random() < 0.8 else "LightCool", bevel=0, seg=1)
                row.append((y, zz + U / 2))
            ports.append(row)
        z += U * 0.15
    for q in range(3):                                           # 跳线
        A, Bp = ports[q * 2], ports[q * 2 + 1]
        for i in range(24):
            if a.rnd.random() < 0.28:
                continue
            p, r = A[i], Bp[min(23, max(0, i + a.rnd.choice((-2, -1, 0, 0, 1, 2))))]
            o = a.rnd.uniform(0.024, 0.040)
            m = a.rnd.choice(["PlasticBlue", "PlasticBlue", "PlasticYellow", "PlasticGrey", "PlasticRed", "PlasticGreen"])
            zm = (p[1] + r[1]) / 2 - a.rnd.uniform(0.0, 0.012)
            a.tube([(xf + 0.002, p[0], p[1]), (xf + o * 0.7, p[0], p[1]), (xf + o, (p[0] + r[0]) / 2, zm), (xf + o * 0.7, r[0], r[1]), (xf + 0.002, r[0], r[1])], 0.0022, m, seg=6, fillet=0.012)
            for c in (p, r):
                a.box((xf + 0.006, c[0], c[1]), (0.010, 0.010, 0.009), "PlasticWhite", bevel=0.001, seg=1)
    zz = unit(1, "MetalBlack", deep=0.05)                        # 盲板
    zz = unit(1, "PlasticDark")                                   # KVM抽屉
    a.box((xf + 0.004, 0, zz + U / 2), (0.010, 0.16, 0.014), "Alu", bevel=0.003)
    for q in range(3):                                           # 刀片机箱/防火墙/光纤框
        n, m = ((4, "MetalGrey"), (1, "MetalRed"), (2, "PlasticDark"))[q]
        zz = unit(n, m)
        if q == 0:
            for i in range(8):
                y = -hw + 0.008 + (2 * hw - 0.016) * (i + 0.5) / 8
                a.box((xf + 0.004, y, zz + n * U / 2), (0.008, 0.050, n * U - 0.012), "MetalDark", bevel=0.0015, seg=1)
                a.box((xf + 0.0083, y, zz + n * U * 0.42), (0.0015, 0.036, n * U * 0.52), "GrilleDark", bevel=0, seg=1, uvscale=3)
                a.box((xf + 0.0105, y + 0.017, zz + n * U * 0.84), (0.006, 0.006, 0.030), "PlasticBlue", bevel=0.001, seg=1)
                for k in range(3):
                    a.box((xf + 0.0083, y - 0.014 + k * 0.008, zz + n * U * 0.86), (0.0012, 0.004, 0.004), "LedGreen" if a.rnd.random() < 0.8 else "LightPanel", bevel=0, seg=1)
        elif q == 1:
            for i in range(8):
                a.box((xf + 0.001, -0.02 + i * 0.022, zz + U / 2), (0.003, 0.014, 0.013), "Black", bevel=0, seg=1)
            a.picture(LED_ROW, (xf + 0.0012, -0.13, zz + U / 2), 0.08, 0.018)
        else:
            for i in range(24):
                for k in range(2):
                    y = -hw + 0.026 + i * 0.0168
                    a.box((xf + 0.002, y, zz + U * (0.5 + k)), (0.006, 0.010, 0.016), "PlasticBlue" if k else "PlasticGreen", bevel=0.0008, seg=1)
                    if a.rnd.random() < 0.5:                        # 橙色光纤垂到侧边
                        e = -1 if i < 12 else 1
                        o = a.rnd.uniform(0.022, 0.036)
                        a.tube([(xf + 0.004, y, zz + U * (0.5 + k)), (xf + o, y, zz + U * (0.4 + k)), (xf + o, y + e * 0.03, zz - 0.01), (xf + o * 0.8, e * (hw + 0.022), zz - 0.10), (xf + 0.012, e * (hw + 0.026), zz - 0.30)], 0.0012, "PlasticOrange" if k else "PlasticYellow", seg=5, fillet=0.03, caps=False)
    while z + U < h - 0.06:
        zz = unit(1, "MetalBlack", deep=0.05)
    glass_door(a, x1 - 0.004, -w + 0.001, w - 0.001, 0.060, h - 0.012, B, f=0.034, t=0.022, hinge=-1, hmat="SteelDark", glass=None)
    for s in (-1, 1):                                            # 玻璃的黑色丝印边(整块玻璃在深色设备前会发白，只留边框和反光条)
        a.box((x1 + 0.006, s * (w - 0.044), (0.060 + h - 0.012) / 2), (0.004, 0.020, h - 0.145), "GlossBlack", bevel=0.0005, seg=1)
        a.box((x1 + 0.006, 0, 0.114 if s < 0 else h - 0.066), (0.004, 2 * w - 0.108, 0.026), "GlossBlack", bevel=0.0005, seg=1)
    a.box((x1 + 0.0195, w - 0.021, 1.02), (0.006, 0.026, 0.14), "Chrome", bevel=0.0025)                                         # 摇把锁
    a.box((x1 + 0.0225, w - 0.021, 1.025), (0.005, 0.014, 0.10), "PlasticBlack", bevel=0.002)
    a.box((x1 + 0.0186, 0, h - 0.032), (0.0012, 0.10, 0.012), "Chrome", bevel=0.0004, seg=1)


# ------------------------------------------------------------------ 更衣柜
STROKES = {                                                      # 单线数字，格子0.6x1
    "0": [[(0.3, 1), (0.06, 0.85), (0.0, 0.5), (0.06, 0.15), (0.3, 0), (0.54, 0.15), (0.6, 0.5), (0.54, 0.85), (0.3, 1)]],
    "1": [[(0.12, 0.80), (0.34, 1), (0.34, 0)]],
    "2": [[(0.04, 0.78), (0.14, 0.95), (0.34, 1), (0.54, 0.88), (0.54, 0.64), (0.02, 0), (0.6, 0)]],
    "3": [[(0.04, 0.88), (0.28, 1), (0.54, 0.86), (0.50, 0.60), (0.24, 0.53), (0.54, 0.42), (0.58, 0.18), (0.30, 0), (0.02, 0.12)]],
    "4": [[(0.46, 0), (0.46, 1), (0.0, 0.28), (0.62, 0.28)]],
    "5": [[(0.54, 1), (0.10, 1), (0.06, 0.56), (0.32, 0.62), (0.58, 0.42), (0.54, 0.12), (0.28, 0), (0.02, 0.10)]],
    "6": [[(0.48, 0.96), (0.16, 0.72), (0.02, 0.34), (0.12, 0.06), (0.32, 0), (0.54, 0.10), (0.58, 0.36), (0.40, 0.54), (0.10, 0.44)]],
}


def number(a, text, x, y, z, h, mat="Black"):
    """朝+X的单线数字，(y,z)=中心。"""
    step = h * 0.85
    for i, ch in enumerate(text):
        y0 = y + (i - (len(text) - 1) / 2) * step - 0.3 * h
        for line in STROKES[ch]:
            a.tube([(x, y0 + u * h, z + (v - 0.5) * h) for u, v in line], None, mat, flat=(0.0008, h * 0.13), smooth=60)


@asset("Locker", (0.45, 1.20, 1.85), body="MetalGrey", doors=("MetalBlue", "MetalBlue", "MetalBlue"))
def locker(a, body, doors):
    """上下两层三列铁皮更衣柜：百叶、号牌、扣锁，有两扇挂着钥匙。"""
    x0, x1, w, h = -0.225, 0.198, 0.60, 1.85
    a.span(x0 + 0.015, x1 - 0.02, -w + 0.012, w - 0.012, 0.0, 0.08, "MetalDark", bevel=0.002)
    for s in (-1, 1):
        a.span(x0, x1 + 0.020, *sorted((s * w, s * (w - 0.012))), 0.08, h, body, bevel=0.003)
    a.span(x0, x0 + 0.006, -w + 0.01, w - 0.01, 0.08, h, body, bevel=0)
    cw = (2 * w - 0.024) / 3
    ys = [-w + 0.012 + i * cw for i in range(4)]
    for y in ys[1:3]:
        a.span(x0 + 0.005, x1 + 0.020, y - 0.005, y + 0.005, 0.081, h - 0.001, body, bevel=0.002)
    mid = (0.08 + h) / 2
    for z0, z1 in ((0.08, 0.098), (mid - 0.009, mid + 0.009), (h - 0.018, h)):
        a.span(x0 + 0.004, x1 + 0.0195, -w + 0.011, w - 0.011, z0, z1, body, bevel=0.002)
    for c in range(3):
        for r in range(2):
            y0, y1 = ys[c] + (0.0015 if c == 0 else 0.0065), ys[c + 1] - (0.0015 if c == 2 else 0.0065)
            z0, z1 = (0.0995, mid - 0.0105) if r == 0 else (mid + 0.0105, h - 0.0195)
            m = doors[c]
            H, D = z1 - z0, y1 - y0
            with a.at((x1 + 0.001, y0, z0), (0, 0, 0)):                        # 合页在-Y侧
                a.box((0.009, D / 2, H / 2), (0.018, D - 0.002, H - 0.002), m, bevel=0.003, grain="z")
                yc = D / 2
                for base in (H - 0.16, 0.06):                      # 上下各一组百叶
                    for k in range(6):
                        a.box((0.0182, yc, base + k * 0.017), (0.0012, 0.15, 0.0065), "Black", bevel=0, seg=1)
                        a.box((0.0205, yc, base + 0.0050 + k * 0.017), (0.0075, 0.156, 0.0028), m, bevel=0.0010, seg=1, rot=(0, 40, 0))
                a.box((0.0192, yc, H - 0.235), (0.0025, 0.085, 0.042), "Alu", bevel=0.0010, seg=1)          # 号牌
                a.box((0.0208, yc, H - 0.235), (0.0012, 0.075, 0.032), "LacWhite", bevel=0.0004, seg=1)
                number(a, "0" + str((1 - r) * 3 + c + 1), 0.0218, yc, H - 0.235, 0.021)
                for q in (-0.038, 0.038):
                    a.sphere((0.0206, yc + q, H - 0.235), 0.0018, "Steel", seg=6)
                ly = D - 0.040                                    # 扣手+锁
                a.box((0.0190, ly, H * 0.50), (0.004, 0.038, 0.115), "PlasticBlack", bevel=0.0018)
                a.box((0.0220, ly, H * 0.50 + 0.018), (0.006, 0.022, 0.058), "Chrome", bevel=0.0026)
                a.cyl((0.0205, ly, H * 0.50 - 0.036), (0.0245, ly, H * 0.50 - 0.036), 0.0085, "Chrome", seg=18)
                a.box((0.0247, ly, H * 0.50 - 0.036), (0.0005, 0.0018, 0.008), "Black", bevel=0, seg=1)
                if (c, r) in ((0, 1), (1, 0)):                    # 挂着钥匙
                    a.box((0.030, ly, H * 0.50 - 0.036), (0.012, 0.002, 0.007), "Brass", bevel=0.0005, seg=1)
                    a.tube([(0.036 + 0.009 * math.cos(t), ly, H * 0.50 - 0.044 + 0.009 * math.sin(t)) for t in [2 * math.pi * q / 16 for q in range(16)]], 0.0010, "Steel", seg=5, closed=True)
                    a.box((0.036, ly, H * 0.50 - 0.072), (0.003, 0.018, 0.038), "PlasticYellow" if c else "PlasticRed", bevel=0.0012, seg=1)
                if (c, r) == (1, 1):                              # 门上贴的纸
                    a.picture("Signs/map", (0.0188, D * 0.40, H * 0.50), 0.16, 0.12)
                if (c, r) == (2, 0):
                    a.picture("Goods/label", (0.0188, D * 0.36, H * 0.46), 0.075, 0.050)
                    a.picture("Posters/art2", (0.0192, D * 0.44, H * 0.56), 0.06, 0.075)
                if (c, r) in ((2, 1), (0, 0)):                     # 挂锁
                    a.tube([(0.024, ly - 0.007, H * 0.50 - 0.052), (0.028, ly - 0.007, H * 0.50 - 0.036), (0.028, ly + 0.007, H * 0.50 - 0.036), (0.024, ly + 0.007, H * 0.50 - 0.052)], 0.0020, "Chrome", seg=6, fillet=0.006)
                    a.box((0.0262, ly, H * 0.50 - 0.066), (0.011, 0.026, 0.028), "Brass", bevel=0.003)
                for q in (0.10, H - 0.10):
                    a.cyl((0.013, -0.0012, q - 0.025), (0.013, -0.0012, q + 0.025), 0.0042, "Steel", seg=10)
    a.hit(x0, x1 + 0.02, -w, w, 0.0, h)


# ------------------------------------------------------------------ 接待沙发
@asset("OfficeSofa", (0.85, 1.80, None), hide="LeatherBlack", frame_m="Chrome")
def office_sofa(a, hide, frame_m):
    """方盒子三人位皮沙发：镀铬框脚，坐垫、靠垫、扶手都是方正的缝线皮块。"""
    W, D = 1.80, 0.85
    for s in (-1, 1):                                            # 口字框脚
        y = s * (W / 2 - 0.14)
        rect_frame(a, y, -D / 2 + 0.05, D / 2 - 0.05, 0.0, 0.138, 0.050, 0.020, frame_m)
    for x in (-D / 2 + 0.12, D / 2 - 0.12):
        a.box((x, 0, 0.125), (0.04, W - 0.24, 0.022), "MetalBlack", bevel=0.003)
    kw = dict(wrinkle=0.003, piping=hide)
    a.cushion((0.0, 0, 0.215), (D - 0.02, W - 0.02, 0.165), hide, puff=0.003, round_=0.022, res=0.06, **kw)                        # 底座
    for s in (-1, 1):                                            # 扶手
        a.cushion((0.0, s * (W / 2 - 0.065), 0.425), (D - 0.004, 0.13, 0.37), hide, puff=0.006, round_=0.024, res=0.05, **kw)
        a.tube([(D / 2 - 0.004, s * (W / 2 - 0.065), 0.27), (D / 2 - 0.004, s * (W / 2 - 0.065), 0.59)], 0.0022, hide, seg=6)
    a.cushion((-D / 2 + 0.085, 0, 0.530), (0.50, W - 0.262, 0.165), hide, puff=0.004, round_=0.026, rot=(0, 90, 0), res=0.06, **kw)     # 靠背
    n, iw = 3, W - 0.268
    for i in range(n):
        y = (i - 1) * iw / n
        a.cushion((0.085, y, 0.372), (D - 0.185, iw / n - 0.003, 0.155), hide, puff=0.020, round_=0.032, dent=0.012, wrinkle=0.007, piping=hide, res=0.03)
        with a.at((-0.165, y, 0.445), (0, -9, 0)):
            a.cushion((0, 0, 0.165), (0.345, iw / n - 0.006, 0.135), hide, puff=0.026, round_=0.036, rot=(0, 90, 0), wrinkle=0.008, piping=hide, res=0.03)
            for q in (-1, 1):                                     # 拉扣
                a.sphere((0.0655, q * iw / n * 0.22, 0.175), 0.011, hide, seg=12, scale=(0.45, 1, 1))
    a.pillow((-0.035, W / 2 - 0.34, 0.635), (0.38, 0.38, 0.13), "TweedGrey", rot=(0, 72, 14))
    a.hit(-D / 2, -D / 2 + 0.22, -W / 2 + 0.13, W / 2 - 0.13, 0.0, 0.79)
    a.hit(-D / 2 + 0.22, D / 2, -W / 2 + 0.13, W / 2 - 0.13, 0.0, 0.46)
    for s in (-1, 1):
        a.hit(-D / 2, D / 2, *sorted((s * W / 2, s * (W / 2 - 0.13))), 0.0, 0.61)
