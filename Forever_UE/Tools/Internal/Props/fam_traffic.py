# 红绿灯(Source/Forever/Element/TrafficLightElement.cpp)：框架 + 红/黄/绿三个灯片，四个网格共用同一个原点(灯杆底部中心)，
# 按真实尺寸建模(运行时不再放大)。灯片朝UE的-X(建模坐标同为-X)，对着驶来的车。
# 灯片是贴在灯箱前面的薄圆片，材质是 M_TrafficLamp 的实例：亮灭由逐实例数据0控制(见 import_props.py)。
import math

from props import prop

POLE_H = 3.05        # 灯箱底
BOX_W, BOX_D, BOX_H = 0.44, 0.30, 1.20
LAMP_R = 0.125
FRONT = -BOX_D / 2    # 灯箱前面(朝-X)的x
LAMP_Z = {"Red": POLE_H + BOX_H - 0.22, "Yellow": POLE_H + BOX_H / 2, "Green": POLE_H + 0.22}


@prop("SM_TrafficLight_Frame", "traffic", keep_origin=True)
def traffic_frame(a):
    """灯杆、底座、灯箱、遮光檐、背板。"""
    a.span(-0.20, 0.20, -0.20, 0.20, 0.0, 0.10, "Concrete", bevel=0.01)                     # 混凝土底座
    a.cyl((0, 0, 0.10), (0, 0, 0.30), 0.11, "MetalDark", r2=0.085, seg=24)                    # 杆根
    a.cyl((0, 0, 0.30), (0, 0, POLE_H + 0.05), 0.065, "MetalDark", r2=0.055, seg=24)          # 灯杆
    for z in (0.95, 2.4):                                                                     # 抱箍
        a.cyl((0, 0, z), (0, 0, z + 0.05), 0.07, "MetalBlack", seg=24)
    a.span(-0.10, 0.10, -0.17, -0.07, 1.05, 1.30, "MetalYellow", bevel=0.01)                  # 行人按钮盒
    a.cyl((-0.10, -0.12, 1.20), (-0.115, -0.12, 1.20), 0.03, "PlasticBlack", seg=16)
    with a.at((0, 0, POLE_H)):
        a.span(-BOX_D / 2, BOX_D / 2, -BOX_W / 2, BOX_W / 2, 0.0, BOX_H, "MetalBlack", bevel=0.02)  # 灯箱
        a.span(BOX_D / 2, BOX_D / 2 + 0.02, -0.33, 0.33, -0.10, BOX_H + 0.10, "MetalBlack", bevel=0.008)  # 背板
        for s in (-1, 1):                                                                     # 背板白边
            a.span(BOX_D / 2 + 0.02, BOX_D / 2 + 0.025, s * 0.33 - 0.025, s * 0.33 + 0.025, -0.10, BOX_H + 0.10, "MetalWhite", bevel=0.002)
        for z in (-0.10, BOX_H + 0.10):
            a.span(BOX_D / 2 + 0.02, BOX_D / 2 + 0.025, -0.33, 0.33, z - 0.025, z + 0.025, "MetalWhite", bevel=0.002)
    for z in LAMP_Z.values():                                                                 # 灯座黑圈 + 遮光檐(上半圈)
        a.cyl((FRONT + 0.002, 0, z), (FRONT - 0.012, 0, z), LAMP_R + 0.025, "PlasticBlack", seg=32)
        pts = []
        for i in range(13):
            t = math.pi * i / 12
            pts.append((0.0, -math.cos(t) * (LAMP_R + 0.03), z + math.sin(t) * (LAMP_R + 0.03)))
        for k in range(len(pts) - 1):
            (_, y0, z0), (_, y1, z1) = pts[k], pts[k + 1]
            yc, zc = (y0 + y1) / 2, (z0 + z1) / 2
            ang = math.degrees(math.atan2(z1 - z0, y1 - y0))
            a.box((FRONT - 0.13, yc, zc), (0.24, math.hypot(y1 - y0, z1 - z0) + 0.004, 0.008), "MetalBlack", bevel=0.001, rot=(ang, 0, 0))
    a.hit_capsule((0, 0, 0.1), (0, 0, POLE_H), 0.09)
    a.hit(-BOX_D / 2, BOX_D / 2, -BOX_W / 2, BOX_W / 2, POLE_H, POLE_H + BOX_H)


def lamp(color):
    def build(a):
        a.no_hit()
        z = LAMP_Z[color]
        a.cyl((FRONT - 0.012, 0, z), (FRONT - 0.020, 0, z), LAMP_R, "Lamp" + color, seg=32, bevel=0.003)
    build.__doc__ = color + "灯片"
    return build


for _c in ("Red", "Yellow", "Green"):
    prop("SM_TrafficLight_" + _c, "traffic", keep_origin=True, nanite=False)(lamp(_c))
