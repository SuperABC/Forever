# 车灯流程共用的配置：每种载具的蓝图/网格、灯罩怎么从原模型里挑、真实光源放哪。
# export_vehicle_meshes.py(UE)、make_lamp_mesh.py(离线)、set_vehicle_lights.py(UE) 都读这里，流程见 README.md "车灯"。
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))  # Forever_UE
SAMPLE_CONTENT = os.path.abspath(os.path.join(ROOT, "..", "Forever_Mod", "Sample", "UE", "Sample", "Plugins", "Sample", "Content")).replace("\\", "/")


def out_dir():
    return os.path.join(ROOT, "Saved", "VehicleLamps")


# 每种车：
#   blueprint：载具蓝图(取它 CarMesh 的骨骼网格)；或 mesh：只给网格的线路车(灯罩并进这个网格，常亮)。
#   lamp_mesh：灯罩静态网格放哪(有蓝图的车)。
#   lamps：从原模型里挑灯罩面的规则，按顺序挑，挑过的面不重复(规则字段见 make_lamp_mesh.py 的 select)。slot = Head/Tail/Red/Green。
#   spots：真实光源(SpotLight，挂 CarMesh)：name、location(车身坐标 cm)、pitch/yaw(度)，可选 intensity(坎德拉)/radius/inner/outer/color。
#   graph_elsewhere：组件和事件不由 set_vehicle_lights.py 加(坦克的事件图由 Sample 的 make_tank_blueprints.py 整张生成)。
# 坐标是 UE 的车身本地坐标(cm，车头 +X、右 +Y、上 +Z)，用 make_lamp_mesh.py --explore 找。
HEADLIGHT = {"intensity": 3000.0, "radius": 3000.0, "inner": 15.0, "outer": 35.0, "pitch": -5.0}


def headlights(x, y, z, **extra):
    return [dict(HEADLIGHT, name="HeadLightL", location=(x, -y, z), **extra), dict(HEADLIGHT, name="HeadLightR", location=(x, y, z), **extra)]


def train_lamps(slot, sx):
    """火车一端(sx=+1 车头 +X，-1 车尾)的灯罩规则：下方左右两条灯条按自发光贴图挑；上方左右各上下两个小方灯取朝外斜前方的镜片面。"""
    def xr(a, b):
        return sorted((a * sx, b * sx))
    rules = [{"slot": slot, "box": xr(950, 1100) + [-130, 130, 55, 80], "emission": ["emission", 0.2]}]
    for sy in (1, -1):
        for z0, z1 in ((116, 130), (146, 162)):
            # 车头那端镜片在 x≈1030，车尾那端在 x≈1050；按块取、块不超过 15cm，去掉车身上法线碰巧相近的细长三角形。
            rules.append({"slot": slot, "box": xr(1020, 1060) + sorted((58 * sy, 80 * sy)) + [z0, z1],
                          "facing": [0.78 * sx, 0.62 * sy, -0.1], "facing_min": 0.97, "parts": True, "max_size": 15})
    return rules


VEHICLES = {
    "arcade": {
        "blueprint": "/Game/3rdParty/Cars_for_Arcade_Demolition_Racing_Games/Actor/BP_VehicleElement",
        "lamp_mesh": "/Game/3rdParty/Cars_for_Arcade_Demolition_Racing_Games/StaticMeshes/SM_Arcade_Lamps",
        "lamps": [
            {"slot": "Head", "material": "Light"},
            {"slot": "Head", "material": "Glass", "box": [195, 300, -100, 100, 55, 85]},   # 前灯外罩
            {"slot": "Tail", "material": "Red_light"},
            {"slot": "Tail", "material": "Glass", "box": [-300, -195, -100, 100, 80, 115]},  # 尾灯外罩
        ],
        "spots": headlights(232, 70, 75),
    },
    "cicada": {
        "blueprint": "/Game/3rdParty/Cicada_-_Retro_Cartoon_Car/Actor/BP_CicadaElement",
        "lamp_mesh": "/Game/3rdParty/Cicada_-_Retro_Cartoon_Car/cicada_retro_cartoon_car/SkeletalMeshes/SM_Cicada_Lamps",
        "lamps": [
            {"slot": "Head", "material": "CICADA_LAMPS", "box": [0, 300, -100, 100, 0, 200]},
            {"slot": "Tail", "material": "CICADA_LAMPS", "box": [-300, 0, -100, 100, 0, 200]},
        ],
        "spots": headlights(175, 72, 82),
    },
    "generic": {
        "blueprint": "/Game/3rdParty/Generic_Sedan_Car/Actor/BP_GenericSedanElement",
        "lamp_mesh": "/Game/3rdParty/Generic_Sedan_Car/generic_sedan_car/SkeletalMeshes/SM_GenericSedan_Lamps",
        "lamps": [
            {"slot": "Head", "material": ["Glass_-_Clear", "Glass_-_Clear_-_Bumps"]},
            {"slot": "Tail", "material": ["Glass_-_Red", "Glass_-_Red_-_Rough"]},
        ],
        "spots": headlights(240, 70, 68),
    },
    "truck": {
        "blueprint": "/Game/3rdParty/ZIL_130__body____Lowpoly/Actor/BP_TruckElement",
        "lamp_mesh": "/Game/3rdParty/ZIL_130__body____Lowpoly/StaticMeshes/SM_Truck_Lamps",
        "lamps": [
            {"slot": "Head", "material": ["ZIL130_Headlight", "ZIL130_Light"]},
            # 模型没有尾灯：货箱后板下角各加一块(2026-12-12 用户同意过"没有的就在合适位置加上面片")。
            {"slot": "Tail", "quad": [-279.0, -80.0, 100.0, 18.0, 10.0, "-X"]},
            {"slot": "Tail", "quad": [-279.0, 80.0, 100.0, 18.0, 10.0, "-X"]},
        ],
        "spots": headlights(270, 75, 78),
    },
    "bus": {
        "blueprint": "/Game/3rdParty/PAZ_652/Actor/BP_BusElement",
        "lamp_mesh": "/Game/3rdParty/PAZ_652/StaticMeshes/SM_Bus_Lamps",
        "lamps": [
            {"slot": "Head", "material": "PAZ_HLGlass"},
            # 车尾两侧的灯具(下面两层)
            {"slot": "Tail", "material": "PAZ_BodyDetals", "box": [-355, -345, -120, -100, 65, 130], "parts": True, "max_size": 20},
            {"slot": "Tail", "material": "PAZ_BodyDetals", "box": [-355, -345, 100, 120, 65, 130], "parts": True, "max_size": 20},
        ],
        "spots": headlights(430, 99, 80),
    },
    "plane": {
        "blueprint": "/Game/3rdParty/Low-poly_Airplane/Actor/BP_PlaneElement",
        "lamp_mesh": "/Game/3rdParty/Low-poly_Airplane/StaticMeshes/SM_Plane_Lamps",
        "lamps": [
            {"slot": "Red", "box": [-250, 40, -1000, -940, 320, 370]},     # 左翼尖(航行灯：左红右绿)
            {"slot": "Green", "box": [-250, 40, 940, 1000, 320, 370]},     # 右翼尖
            {"slot": "Head", "box": [-1100, -960, -10, 10, 330, 505], "facing": [-1, 0, 0]},  # 垂尾后缘朝后的面(白色尾灯)
        ],
        # 着陆灯两盏：机翼前缘前下方(放在机翼表面上会把机翼自己照得过曝)
        "spots": headlights(90, 450, 300, intensity=6000.0, radius=8000.0, outer=25.0, pitch=-4.0),
    },
    "boat": {
        "blueprint": "/Game/3rdParty/Trawler/Actor/BP_BoatElement",
        "lamp_mesh": "/Game/3rdParty/Trawler/StaticMeshes/SM_Boat_Lamps",
        "lamps": [
            {"slot": "Red", "material": "misc", "box": [-110, -100, -40, -24, 555, 625]},    # 桅杆左舷灯板
            {"slot": "Green", "material": "misc", "box": [-110, -100, 24, 40, 555, 625]},    # 右舷
            {"slot": "Head", "material": "metal_noir_ancre_et_misc", "box": [-120, -100, -5, 5, 624, 655]},  # 桅顶白灯
        ],
        # 驾驶舱顶前沿一盏探照灯
        "spots": [dict(HEADLIGHT, name="SearchLight", location=(135.0, 0.0, 425.0), intensity=8000.0, radius=6000.0, outer=30.0, pitch=-8.0)],
    },
    "tank": {
        "blueprint": "/Sample/T-34-85/Actor/BP_TankElement",
        "lamp_mesh": "/Sample/T-34-85/Models/SM_T34_Lamps",
        "graph_elsewhere": "Forever_Mod/Sample/UE/Sample/Scripts/make_tank_blueprints.py",
        "lamps": [
            # 前装甲上左右两个大灯，只取朝前的那面
            {"slot": "Head", "material": "M_T34_Detail", "box": [165, 200, -65, -38, 88, 118], "facing": [1, 0, 0], "facing_min": 0.6},
            {"slot": "Head", "material": "M_T34_Detail", "box": [165, 200, 55, 80, 88, 118], "facing": [1, 0, 0], "facing_min": 0.6},
        ],
    },
    "train": {
        "mesh": "/Game/3rdParty/SciFiTram/StaticMeshes/SciFiTram",
        # 模型自带的自发光贴图：车头下方左右两条黄色灯条(约 35x8cm)，用它挑灯罩面；
        # 灯条上方左右各上下两个小方灯(约 8cm)按零件整块取(只按贴图挑只挑得到一两个三角形，几乎看不见)。
        "textures": {"emission": "/Game/3rdParty/SciFiTram/Textures/4k_SciFi_tram_emission"},
        "lamps": train_lamps("Head", 1) + train_lamps("Tail", -1),
    },
}
