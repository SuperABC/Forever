# 私家车(fam_auto.py)用的车漆 + 所有载具共用的车窗玻璃 VehicleGlass。橡胶、塑料、铬、皮革等用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402
import props      # noqa: E402

props.glass("VehicleGlass", "c4d2d6", 0.06, glancing=0.65)        # 车窗(半透明，从外面看得见内饰)；卡车、公交、飞机、船也用。
#   2026-12-29 按要求再调透明：正面不透明度 0.10→0.06，斜视时光泽项 0.85→0.65，仍保留菲涅尔反光

for _n, _c in dict(Black="23262c", Silver="a3a7ac", Yellow="ffb400", Olive="4b5338", Cream="e7dcc0").items():
    materials.mat("AutoPaint" + _n, "Gloss", _c, rough=0.6, normal=0.0)
