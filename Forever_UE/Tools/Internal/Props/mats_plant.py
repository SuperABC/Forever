# 作物和草(fam_plant.py)用到的新材质：现成的 Leaf*/GrassBlade/Flower* 不够的颜色。树的材质在 mats_tree.py。
# 叶子一律复用 Leaf 贴图套(U沿主脉，0.25米一片)，花瓣复用 Velvet，树皮复用 Plank(同 Bark)。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials

# 庄稼：麦秆/麦穗金黄，稻叶青绿/稻穗黄绿，卷心菜的菜心和外叶
materials.family("Leaf", dict(PlantWheat="c2a04c", PlantWheatEar="dcb65a", PlantRice="7ba63a", PlantRiceEar="cdbb62", PlantCabbage="bcd494", PlantCabbageLeaf="6f9c66"))
# 番茄架的竹竿、向日葵花盘
materials.mat("PlantBamboo", "Birch", "d9c88a", rough_add=0.10)
materials.mat("PlantSunflowerDisc", "Velvet", "4a3018")
