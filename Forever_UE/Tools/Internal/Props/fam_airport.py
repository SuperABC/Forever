# 机场跑道边线。原生的 2m×0.12m 白线沿 X 铺，原点在中心底面，游戏里按跑道长度和线宽拉伸/平铺在后方停机坪上。
import flib  # noqa: F401  (让 bpy/materials 提前就绪，和 fam_infra.py 一致的导入顺序)

from props import prop


@prop("SM_Airport_RunwayEdge", "part", keep_origin=True)
def airport_runway_edge(a):
    """机场跑道白边线：2×0.12m 的白色标线；无碰撞，以中心底面为原点。"""
    a.box((0.0, 0.0, 0.0125), (2.0, 0.12, 0.025), "GlossWhite", bevel=0.004, seg=1, smooth=80.0)
    a.no_hit()
