# 卡车和公交(fam_truck.py)用到的新材质。其余(橡胶、黑塑料、镀铬、铝、格栅…)用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402
import props      # noqa: E402

# 驾驶室车漆(亮面)：每款卡车一个颜色
for _n, _c in dict(TruckPaintBlue="234f8c", TruckPaintGreen="2c6a48", TruckPaintOrange="d06a1a", TruckPaintRed="a8221d", TruckPaintWhite="e9e8e3").items():
    materials.mat(_n, "Gloss", _c, rough=0.6)
materials.mat("TruckBoxPanel", "PaintMetal", "dfe1e0", wear=0.15)      # 厢式货车的铝合金厢板
materials.mat("TruckReeferWhite", "Gloss", "f2f3f0", rough=0.9)        # 冷藏车的玻璃钢保温板
materials.mat("TruckDumpOrange", "PaintMetal", "c85f18", wear=0.9)     # 自卸车翻斗(磨损重)
materials.mat("TruckDeckGrey", "PaintMetal", "6f767c", wear=0.6)       # 平板车栏板
materials.mat("TruckTankSilver", "Steel", "c9ccd0", rough_add=0.08)    # 油罐(拉丝铝)
materials.mat("TruckChassis", "PaintMetal", "1d1e21", wear=0.25)       # 大梁、车桥、支架
materials.mat("TruckSeat", "Upholstery", "4a4f58")                     # 驾驶室座椅面料
# 公交
materials.mat("BusPaintCream", "Gloss", "ece9dd", rough=0.6)
materials.mat("BusPaintTeal", "Gloss", "1d7d74", rough=0.6)
materials.mat("BusFloor", "Rubber", "5d646b")                          # 车内防滑地胶
materials.mat("BusSeatShell", "Plastic", "2f5f9a")                     # 乘客座椅(注塑)
materials.mat("BusSeatPad", "Upholstery", "d18a2a")                    # 座椅软垫
materials.mat("BusRail", "PaintMetal", "e0b21a", wear=0.1)             # 黄色扶手立杆
# 车窗：和小汽车共用同一种半透明玻璃，谁先加载谁登记
if "VehicleGlass" not in props.GLASS:
    props.glass("VehicleGlass", "c4d2d6", 0.06, glancing=0.65)      # 值同 mats_auto.py
