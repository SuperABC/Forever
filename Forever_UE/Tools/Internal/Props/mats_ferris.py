# 摩天轮(fam_ferris.py)用的材质：白色烤漆钢和三种轿厢漆色。木板、混凝土、金属、玻璃、橡胶地垫用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402

materials.mat("FerrisWhite", "PaintMetal", "e8e9e5", wear=0.15)     # 支架、转轮、栏杆、门框的白漆钢
materials.mat("FerrisRed", "PaintMetal", "c8372d", wear=0.15)       # 轿厢漆色
materials.mat("FerrisYellow", "PaintMetal", "e8b420", wear=0.15)
materials.mat("FerrisBlue", "PaintMetal", "2f6fb5", wear=0.15)
