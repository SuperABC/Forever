# 私家车(fam_car.py)用的材质：3 种车漆 + 车窗玻璃。橡胶、塑料、铬、皮革、地毯等都用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402
import props      # noqa: E402

props.glass("VehicleGlass", "8fa6ae", 0.30)        # 车窗(半透明，从外面看得见内饰)

# 车漆：光滑贴图套 Gloss，粗糙度和法线强度压低(高光不发毛)。再加车型就在这里添颜色。
for _n, _c in dict(Navy="1c3557", Red="a8211c", White="e9e9e5").items():
    materials.mat("CarPaint" + _n, "Gloss", _c, rough=0.6, normal=0.3)
