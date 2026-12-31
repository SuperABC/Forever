# 飞机/船/火车车厢(fam_craft.py)用到的新材质，名字都带 Craft 前缀。其余用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402
import props      # noqa: E402

if "VehicleGlass" not in props.GLASS:
    props.glass("VehicleGlass", "c4d2d6", 0.06, glancing=0.65)      # 车窗/舷窗/风挡(和汽车共用同一个名字，值同 mats_auto.py)

# ---- 支线客机 ----
materials.mat("CraftPlaneWhite", "Gloss", "eceeed", rough=0.6)       # 机身白
materials.mat("CraftPlaneNavy", "Gloss", "1b3a5f", rough=0.6)        # 机腹、尾翼深蓝
materials.mat("CraftPlaneAmber", "Gloss", "e59a1f", rough=0.6)       # 腰线琥珀色
materials.mat("CraftPlaneGrey", "PaintMetal", "9da1a6", wear=0.15)   # 短舱下半、起落架舱门
materials.mat("CraftPlaneRadome", "Plastic", "34373c")               # 雷达罩
materials.mat("CraftPropBlade", "PaintMetal", "26282c", wear=0.2)    # 桨叶
materials.mat("CraftCabinWall", "Plastic", "e4e2da")                 # 客舱壁板、行李架
materials.mat("CraftCabinDado", "Plastic", "b4b8bc")                 # 窗下护板
materials.mat("CraftCabinFloor", "Carpet", "39465a")                 # 座椅下地毯
materials.mat("CraftCabinAisle", "Carpet", "7a6a4e")                 # 过道地毯
materials.mat("CraftPlaneSeat", "Upholstery", "2c4c78")              # 座椅面料
# ---- 渔船 ----
materials.mat("CraftTrawlerHull", "PaintMetal", "1d4a66", wear=0.6)                    # 水线以上船壳
materials.mat("CraftTrawlerBottom", "PaintMetal", "7c2f26", wear=0.6, rough_add=0.15)  # 水线以下防污漆
materials.mat("CraftTrawlerWhite", "PaintMetal", "e6e3d8", wear=0.45)                  # 驾驶室、水线带
materials.mat("CraftTrawlerTrim", "PaintMetal", "d9731f", wear=0.5)                    # 桅杆、吊杆、门架
materials.mat("CraftTrawlerDeck", "Plank", "9c9282", rough_add=0.1)                    # 木甲板
materials.mat("CraftNet", "Knit", "2e6b5c")                                            # 渔网
materials.mat("CraftRope", "Wicker", "c8b48a")                                         # 缆绳
# ---- 快艇 ----
materials.mat("CraftGelWhite", "Gloss", "f1f0ea", rough=0.5)         # 玻璃钢胶衣白
materials.mat("CraftGelRed", "Gloss", "b5251d", rough=0.5)           # 腰线红
materials.mat("CraftGelNavy", "Gloss", "18263c", rough=0.6)          # 船底
materials.mat("CraftNonSkid", "Plastic", "b9bbb6", rough_add=0.25)   # 防滑地板
materials.mat("CraftVinylWhite", "Leather", "e6e2d6")                # 座椅人造革
materials.mat("CraftVinylRed", "Leather", "a82a24")
materials.mat("CraftOutboard", "Gloss", "17191c", rough=0.5)         # 舷外机罩
# ---- 列车车厢 ----
materials.mat("CraftTrainWhite", "Gloss", "ecedec", rough=0.55)      # 车体白
materials.mat("CraftTrainTeal", "Gloss", "14676f", rough=0.55)       # 车头、车门、腰线
materials.mat("CraftTrainYellow", "Gloss", "e8b417", rough=0.55)     # 细腰线
materials.mat("CraftTrainDark", "Gloss", "15171a", rough=0.5)        # 窗带
materials.mat("CraftTrainRoof", "PaintMetal", "8a8f95", wear=0.2)    # 车顶、空调
materials.mat("CraftTrainSkirt", "PaintMetal", "474b52", wear=0.3)   # 裙板、转向架
materials.mat("CraftTrainPanel", "Plastic", "e2e2dc")                # 内墙板、顶板
materials.mat("CraftTrainDado", "Plastic", "aab3b8")                 # 窗下墙板
materials.mat("CraftTrainFloor", "Plastic", "565c64", rough_add=0.2)  # 地板
materials.mat("CraftTrainAisle", "Carpet", "2d4a55")                 # 过道
materials.mat("CraftTrainSeat", "Upholstery", "1f5a66")              # 座椅面料
