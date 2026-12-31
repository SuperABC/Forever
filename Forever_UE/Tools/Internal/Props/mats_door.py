# 门(fam_door.py)用到的新材质。其余全部用 Furniture/materials.py 里现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402,F401
import props      # noqa: E402

props.glass("DoorGlass", "a9bcc2", 0.26)        # 门上的透明玻璃(门扇、侧窗、亮子、视窗、车库门小窗)
