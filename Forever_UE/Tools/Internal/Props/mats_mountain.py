# 山区植被和风化岩石的材质。全部复用现有贴图套，只换色调；Sample 的资产仍由 import_props.py 自带一份。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402

LEAF = dict(rough=1.0, rough_add=0.5, normal=0.3)
for _name, _tones in dict(
        MountainOak=("263c20", "3c5a2b", "637b3b", "1b2d18"),       # 厚叶、偏深的橄榄绿
        MountainPine=("1e352d", "2d4c3d", "486957", "162921"),      # 高处的冷暗针叶
        MountainHeath=("354923", "536a33", "7e8e49", "243219")).items():
    for _suffix, _colour in zip(("Dark", "", "Light", "Core"), _tones):
        materials.mat("Tree%sLeaf%s" % (_name, _suffix), "Leaf", _colour, **LEAF)

materials.mat("TreeBarkMountainOak", "BarkFurrow", "776858")
materials.mat("TreeBarkMountainPine", "BarkFurrow", "8a6c59")
materials.mat("TreeBarkMountainHeath", "BarkFurrow", "6d6650")

# 岩石用 Quartz 的石纹贴图压暗；苔是更密的低矮表面，和树的叶材质分开，不随风摆。
materials.mat("RockMountainWarm", "Quartz", "696459", rough_add=0.45)
materials.mat("RockMountainGrey", "Quartz", "555e5c", rough_add=0.45)
materials.mat("RockMountainDark", "Quartz", "424847", rough_add=0.5)
materials.mat("RockMountainMoss", "Leaf", "465a35", rough_add=0.55)
materials.mat("DeadwoodMountainBark", "BarkFurrow", "76685a")
materials.mat("DeadwoodMountainWood", "Oak", "c1aa85", rough_add=0.25)
