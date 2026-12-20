# 窗(fam_window.py)用的材质：两种玻璃 + 三种窗框。玻璃是家具那种抖动镂空的(M_FurnitureGlass)，不是真半透明：全城有几万扇窗，
# 夜里房间亮灯时窗户也要亮，所以窗玻璃用自己的主材质 M_WindowGlass(import_props.py 的 build_window_master)；lit=亮灯时玻璃的颜色。
# 窗网格必须开 Nanite，而 Nanite 不支持半透明(2026-12-18 实测：半透明 + 不开 Nanite 时 GPU 每帧多 5 毫秒)。其余(胶条、五金、窗台板、勒脚)用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402
import props      # noqa: E402

materials.mat("WindowGlass", "Gloss", "a8c0c8", glass=0.3, rough=0.6, lit="ffc98c")        # 普通白玻
materials.mat("WindowGlassTint", "Gloss", "7fae9f", glass=0.42, rough=0.6, lit="ffe9cf")   # 偏蓝绿的镀膜玻璃(办公楼、车站)
materials.mat("WindowFrameWhite", "Lacquer", "ecebe6")                    # 白色塑钢
materials.mat("WindowFrameSilver", "Steel", "b8babc", rough_add=0.14)     # 银色阳极氧化铝
materials.mat("WindowFrameDark", "PaintMetal", "2c2e32", wear=0.12)       # 深灰粉末喷涂铝
