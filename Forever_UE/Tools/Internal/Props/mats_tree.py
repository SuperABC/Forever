# 树(fam_tree.py 的 10 棵、fam_willow.py 的柳树)的材质。树皮贴图 BarkSmooth/BarkFurrow/BarkPlane 在 Furniture/textures.py。
# 叶子：粗糙度拉到 0.9 以上(RoughMul 1 + RoughAdd 0.5)、法线贴图压低；2026-12-26 M_Tree 的 Specular 降为0，逆光不再把叶面反成白色。
# 每种树的叶子三档：暗(树冠里面和底下)、中、亮(顶上和外侧)，另有一种更暗的做叶簇内芯。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402

LEAF = dict(rough=1.0, rough_add=0.5, normal=0.3)
for _name, _tones in dict(
        Poplar=("3d6632", "537c39", "74974a", "1f3520"), Plane=("3a622f", "58803a", "84a24c", "1e341d"), Sophora=("2f5a2c", "467335", "6a9044", "1b301b"),
        Pine=("223e29", "2e5031", "466739", "152418"), Willow=("52742e", "6f9038", "98b052", "2a3d1c")).items():
    for _k, _c in zip(("Dark", "", "Light", "Core"), _tones):
        materials.mat("Tree%sLeaf%s" % (_name, _k), "Leaf", _c, **LEAF)
for _k, _c in zip(("Dark", "", "Light", "Core"), ("d597ad", "ecbccb", "f6e3e9", "b47a92")):      # 樱花
    materials.mat("TreeCherryPetal" + _k, "Velvet", _c, rough=1.0, rough_add=0.3, normal=0.3)
materials.mat("TreeBarkPoplar", "BarkSmooth", "b3b8a3")       # 灰白带皮孔
materials.mat("TreeBarkCherry", "BarkSmooth", "6c4a44")       # 深红褐，横向皮孔
materials.mat("TreeBarkPlane", "BarkPlane")                   # 悬铃木斑驳
materials.mat("TreeBarkPine", "BarkFurrow", "8a6652")         # 红褐
materials.mat("TreeBarkSophora", "BarkFurrow", "6a6157")      # 深灰褐
materials.mat("TreeBarkWillow", "BarkFurrow", "7c6f5d")
