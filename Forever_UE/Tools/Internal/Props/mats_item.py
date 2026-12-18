# 物品掉落模型(fam_item.py)用的材质：纯 Python，Blender 预览和 UE 导入读同一张表。能用家具现成材质的都用现成的，这里只补缺的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials
import props  # noqa: F401

# ---- 汉堡 ----
materials.mat("ItemPaper", "Cotton", "ece4d2", normal=0.4)             # 垫着的油纸
materials.mat("ItemBunCrumb", "Cotton", "ecd9a8")                      # 面包切面
materials.mat("ItemSesame", "Lacquer", "f3e6c4", rough_add=0.3)        # 芝麻
materials.mat("ItemPatty", "Leather", "4a2c1c", rough_add=0.1)         # 煎过的肉饼
# ---- 生牛肉 ----
materials.mat("ItemFoamTray", "Plastic", "eeeeea", rough_add=0.2)      # 发泡托盘
materials.mat("ItemBeef", "Leather", "9a2b28", rough=0.7)              # 生牛肉(比现成的 Meat 鲜红)
materials.mat("ItemBeefFat", "Lacquer", "f2e6d8", rough_add=0.2)       # 脂肪
materials.mat("ItemCardBlack", "Lacquer", "1e1f22", rough_add=0.4)     # 黑色纸腰封
# ---- 麦子 ----
materials.mat("ItemStraw", "Linen", "d9b964")
materials.mat("ItemStrawPale", "Linen", "e6d08c")
materials.mat("ItemStrawDark", "Linen", "9c7c3a")                      # 麦捆芯(从秆缝里露出来的暗处)
materials.mat("ItemWheatEar", "Linen", "cfa043")
materials.mat("ItemTwine", "Wicker", "805c2e")                         # 草绳
# ---- 书 ----
materials.mat("ItemBookSpine", "Leather", "5a3826")                    # 书脊包的棕色皮(和图集里那条书脊同色)
materials.mat("ItemSilkRed", "Velvet", "9c1f2c", rough=0.6)            # 书签带
# ---- 高档服装 ----
materials.mat("ItemSilkNavy", "Velvet", "1c2a4c", rough=0.6)           # 领带
materials.mat("ItemGiftBox", "Lacquer", "181b26", rough_add=0.3)       # 礼盒：藏青特种纸
materials.mat("ItemGiftLining", "Velvet", "e8dcc2")                    # 盒盖内衬
materials.mat("ItemTissue", "Cotton", "f1ead8", normal=0.5)            # 衬纸
# ---- 子弹盒 ----
materials.mat("ItemCardKraft", "Lacquer", "b8946a", rough_add=0.4)     # 手枪弹：牛皮纸盒(现成的 Cardboard 法线起伏对这么小的盒子太粗)
materials.mat("ItemCardBlue", "Lacquer", "24508c", rough_add=0.4)      # 手枪弹：蓝色带
materials.mat("ItemCardOlive", "Lacquer", "55683a", rough_add=0.4)     # 步枪弹：橄榄绿盒
materials.mat("ItemCardCream", "Lacquer", "e8dfc4", rough_add=0.4)
materials.mat("ItemCardYellow", "Lacquer", "e0b12a", rough_add=0.4)    # 霰弹：黄盒
materials.mat("ItemCaseOlive", "Plastic", "49523a", rough_add=0.15)    # 狙击弹硬盒
materials.mat("ItemFoamDark", "Rubber", "34363a")                      # 泡棉
