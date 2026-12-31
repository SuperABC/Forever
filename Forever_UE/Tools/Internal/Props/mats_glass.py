# 碎窗的默认资产(fam_glass.py)用的材质。窗的模型是 mod 指定的，窗被打碎以后的样子全用主程序这几件默认的，
# 见 Source/Forever/Framework/ForeverWindowFrameworkComponent.md。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402

# 发光假窗：窗玻璃主材质 M_WindowGlass 的实例，本身完全镂空(glass=0)、没有窗帘——白天和没亮灯时看不见，
# 夜里房间亮灯时远看和没碎的窗一样亮，走近(GlowNear 以内)渐渐镂空到看不见。
materials.mat("WindowGlowBroken", "Gloss", "a8c0c8", glass=0.0, rough=0.6, lit="ffc98c", curtain=0.0)
# 碎玻璃(飞溅的碎片、地上的碎渣)：不透明的浅色亮面，小碎片用抖动镂空看不清。
materials.mat("GlassShard", "Gloss", "d4e6e4", rough=0.25)
