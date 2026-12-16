# 园区围栏(住宅园区，Basic/map/zone_residence.cpp)。
# 一段长2米沿+X(对应 zone_residence 的 wallUnit=0.2 地图单位；铺设时按段长微调X缩放)，原点在段中心的地面上，
# 两端各半根砖柱，相邻两段拼成一根整柱。柱间矮砖墙上装黑色铁艺栏杆，从外面能看进园区。
from props import prop

L = 2.0          # 一段长
PIL = 0.44       # 砖柱边长(两端各一半)
H_PIL = 1.95     # 砖柱高(不含柱帽)
WALL_H = 0.52    # 矮墙高
WALL_T = 0.30    # 矮墙厚
RAIL_TOP = 1.80  # 栏杆顶(含矛尖)


@prop("SM_Fence_Residence", "fence", keep_origin=True)
def fence_residence(a):
    """住宅园区围栏：砖柱+矮砖墙+铁艺栏杆。"""
    h = L / 2
    for s in (-1, 1):                                            # 两端半根砖柱(+石材柱帽)
        x0, x1 = (h - PIL / 2, h) if s > 0 else (-h, -h + PIL / 2)
        a.span(x0, x1, -PIL / 2, PIL / 2, 0.0, H_PIL, "BrickRed", bevel=0.004)
        cx0, cx1 = (x0 - 0.03, x1) if s > 0 else (x0, x1 + 0.03)
        a.span(cx0, cx1, -PIL / 2 - 0.03, PIL / 2 + 0.03, H_PIL, H_PIL + 0.07, "Coping", bevel=0.01)
        a.span(cx0 + (0.04 if s > 0 else 0.0), cx1 - (0.0 if s > 0 else 0.04), -PIL / 2 + 0.02, PIL / 2 - 0.02, H_PIL + 0.07, H_PIL + 0.13, "Coping", bevel=0.015)
    xa, xb = -h + PIL / 2, h - PIL / 2
    a.span(xa, xb, -WALL_T / 2, WALL_T / 2, 0.0, WALL_H - 0.06, "BrickRed", bevel=0.004)          # 矮墙
    a.span(xa, xb, -WALL_T / 2 - 0.025, WALL_T / 2 + 0.025, WALL_H - 0.06, WALL_H, "Coping", bevel=0.01)  # 压顶
    z0 = WALL_H
    for z in (z0 + 0.10, RAIL_TOP - 0.22):                       # 上下两道横档
        a.span(xa, xb, -0.018, 0.018, z - 0.02, z + 0.02, "MetalBlack", bevel=0.004)
    n = 13
    for i in range(n):                                           # 竖杆+矛尖
        x = xa + (xb - xa) * (i + 0.5) / n
        a.rod((x, 0, z0), (x, 0, RAIL_TOP - 0.07), 0.011, "MetalBlack", seg=8)
        a.cyl((x, 0, RAIL_TOP - 0.07), (x, 0, RAIL_TOP), 0.022, "MetalBlack", r2=0.001, seg=8)
    for i in range(n - 1):                                       # 上横档下面的小圆环装饰
        x = xa + (xb - xa) * (i + 1) / n
        a.tube([(x - 0.045, 0, RAIL_TOP - 0.30), (x, 0, RAIL_TOP - 0.25), (x + 0.045, 0, RAIL_TOP - 0.30), (x, 0, RAIL_TOP - 0.35)], 0.006, "MetalBlack", closed=True, fillet=0.02, seg=6)
    a.hit(-h, h, -PIL / 2, PIL / 2, 0.0, H_PIL + 0.13)
