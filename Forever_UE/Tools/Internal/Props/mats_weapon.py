# 武器(fam_weapon.py)用的材质：纯 Python，Blender 预览和 UE 导入读同一张表。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials
import props

# ---- 金属：深色哑光 ----
materials.mat("WeaponGunmetal", "Steel", "3b3e43", rough_add=0.24, wear=0.35)      # 机匣、护木：磷化/阳极氧化的深灰
materials.mat("WeaponBlued", "Steel", "1f2125", rough_add=0.14, wear=0.45)         # 枪管、套筒：发蓝钢，更黑更亮一点
materials.mat("WeaponBolt", "Steel", "a9aaa8", rough_add=0.08)                     # 枪机、弹膛：抛光的亮钢(从抛壳窗里露出来)
materials.mat("WeaponOlive", "PaintMetal", "4c5438", rough_add=0.10, wear=0.45, normal=0.35)    # 橄榄绿漆：手雷、火箭弹、火箭筒瞄具(东西小，漆面的起伏调弱)
materials.mat("WeaponSmokeBody", "PaintMetal", "8a968a", rough_add=0.08, wear=0.4, normal=0.3)  # 烟雾弹罐体：灰绿漆
materials.mat("WeaponScope", "PaintMetal", "17181a", rough_add=0.12, wear=0.35, normal=0.3)     # 瞄准镜、红点镜外壳：哑光黑漆
# ---- 聚合物/橡胶 ----
materials.mat("WeaponPolymer", "Plastic", "1c1d1f", rough_add=0.18, normal=1.6)    # 握把、枪托：黑色玻纤尼龙
materials.mat("WeaponPolymerTan", "Plastic", "8b7758", rough_add=0.18, normal=1.6)  # 沙色
materials.mat("WeaponPolymerOlive", "Plastic", "4a5240", rough_add=0.18, normal=1.6)  # 狙击枪枪托：橄榄绿
materials.mat("WeaponGrip", "Rubber", "17181a", normal=2.0)                        # 握把贴片、相机蒙皮：带颗粒的橡胶
# ---- 瞄具 ----
materials.mat("WeaponSightDot", "Gloss", "f4f4ee", rough=1.6, emissive=0.35)       # 机械瞄具的白点(夜光漆，微微发亮)
materials.mat("WeaponRedDot", "Gloss", "ff2412", emissive=6.0)                     # 红点镜的红点
materials.mat("WeaponReticle", "Plastic", "050506", rough_add=0.3)                 # 分划线(蚀刻的黑线)


def lens(name, tint, opacity):
    """镜片：UE 里是半透明玻璃(M_Glass)；多记一项 glass 只是让 Blender 预览也透明，导入不看它。"""
    props.glass(name, tint, opacity)
    materials.M[name]["glass"] = opacity


lens("WeaponLens", "9db8c2", 0.16)            # 目镜、红点镜后镜片：要从后面看穿，尽量淡
lens("WeaponLensCoated", "6a4f9a", 0.16)      # 物镜、红点镜前镜片：带紫色镀膜(瞄准时相机就是隔着它看出去，所以也要淡)
lens("WeaponLensDark", "16242c", 0.78)        # 相机镜头前组：深色
