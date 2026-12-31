# 钟楼会堂(fam_landmark.py)用的材质：窗玻璃 + 室内抹灰 + 深色瓦。其余(砖、石、木、五金)用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402
import props      # noqa: E402

materials.mat("LandmarkGlass", "Gloss", "9db6c2", glass=0.30, rough=0.3)      # 窗玻璃：抖动镂空(同家具的玻璃)，半透明的开不了Nanite，而教堂是常驻的
materials.mat("LandmarkPlaster", "Concrete", "efe6d2", rough_add=0.10)        # 室内墙面、侧室吊顶的抹灰
materials.mat("LandmarkRoofTile", "Concrete", "4b5058", rough_add=0.10)       # 深色瓦屋面、钟楼尖顶
