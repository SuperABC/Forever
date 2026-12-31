# 把 make_props.py 生成的道具导入主工程(步骤见README.md)。按 props.json 里每件的类别(props.py 的 KINDS)放到各自文件夹：
#   网格      <folder><mesh>/<名字>                      一律按 props.json 的 nanite 开关；简单碰撞=collision(盒/胶囊)，complex=复杂碰撞当简单碰撞
#   材质实例  <folder><material>/<前缀><材质名>          参数来自 Furniture/materials.py(公式同家具)
#   主材质    /Game/Asset/Core/Building/Material/M_BuildingPart  建筑部件：局部坐标三向投影 × 物体缩放(拉伸、移动都不变形不滑动)
#             /Game/Asset/Core/Roadnet/Traffic/M_TrafficLamp       红绿灯灯片：发光 = LampColor × lerp(OffIntensity, OnIntensity, 逐实例数据0)
#             其余借家具的 /Game/Asset/Core/Room/Material/M_Furniture、M_FurnitureGlass；贴图用对应归属的 Room/Texture(缺的套从 FURN_TEX 导入)
#   props.py 的 EXISTING 里的材质名直接用工程里现成的材质实例。
# 运行(关掉编辑器；可重复运行，已存在则覆盖)：
#   set PROPS_DIR=<make_props.py的输出目录>      贴图目录用 FURN_TEX(默认 Tools/Internal/Furniture/Texture)
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<绝对路径>/Tools/Internal/Props/import_props.py" -unattended -stdout -FullStdOutLogOutput -nosplash
# 可选：PROPS_ONLY=<名字或前缀,...> 只导这些网格；PROPS_PART=masters,materials,meshes 只做其中几步。
# 日志前缀 PROPS，最后一行 "done ok" 才算成功。
import json
import math
import os
import sys
import traceback

import unreal

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "Furniture"))
import materials  # noqa: E402

sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
import importlib  # noqa: E402
import kinds      # noqa: E402
from content_paths import asset_path  # noqa: E402

sys.modules["props"] = kinds     # mats_*.py 里写的是 props.glass / props.glow；props.py 本身要 bpy，这里用不了
for _f in sorted(os.listdir(HERE)):
    if _f.startswith("mats_") and _f.endswith(".py"):
        importlib.import_module(_f[:-3])
import packed     # noqa: E402  载具材质合并：登记 VehiclePacked 槽(EXISTING)，编号表 packed_palette.json
SAMPLE_PROJECT = os.environ.get("PROPS_PROJECT", "") == "sample"    # 在 Sample mod 的 UE 工程里导入 /Sample 下的类别
KINDS = {k: (v["folder"] + v["mesh"], v["folder"] + v["material"], v["prefix"]) for k, v in kinds.KINDS.items() if v["folder"].startswith("/Sample") == SAMPLE_PROJECT}
MASTER_OF = {k: v["master"] for k, v in kinds.KINDS.items()}
EXISTING, LAMPS, GLASS, GLOW = kinds.EXISTING, kinds.LAMPS, kinds.GLASS, kinds.GLOW
EXTRA = {"EpoxyGrey": dict(tex="Gloss", tint="7f858b", rough=1.6), "EpoxyGreen": dict(tex="Gloss", tint="4e7a5e", rough=1.6)}
ROOM_MAT, ROOM_TEX = None, None
PART_MASTER = "/Game/Asset/Core/Building/Material/M_BuildingPart"
LAMP_MASTER = "/Game/Asset/Core/Roadnet/Traffic/M_TrafficLamp"
GLASS_MASTER = "/Game/Asset/Basic/Common/Material/M_Glass"              # 半透明玻璃(车窗、窗、门)
GLOW_MASTER = "/Game/Asset/Core/Roadnet/Lamp/M_LampGlow"               # 路灯灯头：发光 = Color × EmissiveStrength
FOLIAGE_MASTER = "/Game/Asset/Basic/Vegetation/Material/M_Foliage"      # 植物：家具表面公式 + 双面 + 随风摆
WINDOW_MASTER = "/Game/Asset/Core/Window/Material/M_WindowGlass"       # 窗玻璃：家具玻璃(抖动镂空) + 房间亮灯时发光、有的拉着窗帘
TREE_MASTER = "/Game/Asset/Core/Vegetation/Material/M_Tree"            # 树：双面、压低高光、三层风摆(整树弯 + 大枝摆 + 叶片抖) + 阵风
WIND_MPC = "/Game/Asset/Core/Vegetation/Material/MPC_Wind"             # 风参数表，C++ 每帧写(ForeverVegetationFrameworkComponent)
if SAMPLE_PROJECT:
    # Sample mod 的资产放在它自己的插件里(/Sample)，在主工程的编辑器里导入：把插件内容目录挂成 /Sample。
    # mod 的资产不能硬引用主程序的 /Game 资产(mod 自己 cook 时是空引用，见 Forever_Mod/README.md)，所以主材质、贴图、车灯材质都在插件里另放一份。
    SAMPLE_CONTENT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", "Forever_Mod", "Sample", "UE", "Sample", "Plugins", "Sample", "Content")).replace("\\", "/")
    unreal.ForeverAssetTools.mount_content("/Sample/", SAMPLE_CONTENT)
    ROOM_MAT, ROOM_TEX = "/Sample/Material", "/Sample/Texture"
    GLASS_MASTER, GLOW_MASTER, FOLIAGE_MASTER = "/Sample/Material/M_Glass", "/Sample/Material/M_LampGlow", "/Sample/Material/M_Foliage"
    TREE_MASTER = "/Sample/Material/M_Tree"       # 树的主材质也另放一份；它引用的风参数表 MPC_Wind 仍是主工程 /Game 下那个(见 Forever_Mod/README.md"mod 里的树")
    EXISTING = {k: v.replace("/Game/Asset/Basic/Vehicle/Material/", "/Sample/Material/") for k, v in EXISTING.items()}


def full_content(path):
    return path if path.startswith("/Sample") else asset_path(path)


def room_mat(name):
    return ROOM_MAT + "/" + name if SAMPLE_PROJECT else asset_path("Room/Material/" + name)


def room_tex(name):
    return ROOM_TEX + "/" + name if SAMPLE_PROJECT else asset_path("Room/Texture/" + name)


def import_room_files(files):
    if SAMPLE_PROJECT:
        if files:
            import_files(files, ROOM_TEX)
        return
    groups = {}
    for filename, name in files:
        groups.setdefault(room_tex(name).rsplit("/", 1)[0], []).append((filename, name))
    for dest, group in groups.items():
        import_files(group, dest)


TEMP = "/Game/Asset/Core/_props_import"
SRC = os.environ.get("PROPS_DIR", ".")
TEX_SRC = os.environ.get("FURN_TEX", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture", "Texture"))
EMISSIVE_NITS = 150.0
PACKED_LOD_MIN_TRIS = 2000     # 合并材质的静态载具网格超过这个面数才生成 LOD(灯罩这种小网格不用)
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
catalog = json.load(open(os.path.join(SRC, "props.json"), encoding="utf-8"))
tex_info = json.load(open(os.path.join(TEX_SRC, "textures.json"), encoding="utf-8"))
E = unreal


def log(text):
    unreal.log_warning("PROPS " + str(text))


def hex3(h):
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


def spec(name):
    if name in EXTRA:
        s = dict(EXTRA[name])
        s["tint"] = hex3(s["tint"])
        return s
    return materials.M[name]


def lin(c):
    return [v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c]


def import_files(files, dest):
    tasks = []
    for filename, name in files:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=filename, destination_path=dest, destination_name=name, replace_existing=True, automated=True, save=False).items():
            t.set_editor_property(k, v)
        tasks.append(t)
    tools.import_asset_tasks(tasks)


def chosen():
    only = [x for x in os.environ.get("PROPS_ONLY", "").split(",") if x]
    return [n for n in sorted(catalog) if not only or any(n == o or n.startswith(o) for o in only)]


def used():
    """(类别, 材质名) 的集合。"""
    return sorted({(catalog[n]["kind"], m) for n in chosen() for m in catalog[n]["materials"]})


# -------------------------------------------------------------------- 主材质
class Graph:
    def __init__(self, path):
        folder, name = path.rsplit("/", 1)
        if eal.does_asset_exist(path):
            self.m = eal.load_asset(path)
            mel.delete_all_material_expressions(self.m)
        else:
            self.m = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        self.path = path

    def node(self, cls, x, y, **props):
        n = mel.create_material_expression(self.m, getattr(E, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(self, a, out, b, inp):
        assert mel.connect_material_expressions(a, out, b, inp), (self.path, a.get_class().get_name(), out, b.get_class().get_name(), inp)

    def scalar(self, pname, default, x, y):
        return self.node("ScalarParameter", x, y, parameter_name=pname, default_value=default)

    def op(self, cls, x, y, a, b, ao="", bo=""):
        n = self.node(cls, x, y)
        self.link(a, ao, n, "A")
        self.link(b, bo, n, "B")
        return n

    def out(self, node, pin, prop):
        mel.connect_material_property(node, pin, getattr(E.MaterialProperty, prop))

    def save(self, ism=True, nanite=True):
        self.m.set_editor_property("used_with_instanced_static_meshes", ism)
        self.m.set_editor_property("used_with_nanite", nanite)
        mel.layout_material_expressions(self.m)
        mel.recompile_material(self.m)
        if not eal.save_loaded_asset(self.m, False):           # 游戏或编辑器开着时文件被占用，存不进去
            raise RuntimeError("save failed (is the game or the editor open?): " + self.path)


def build_part_master():
    """同家具 M_Furniture 的公式，只是贴图坐标换成局部坐标三向投影：
    P = 局部位置 × 各轴物体缩放(米)，按局部法线的主轴取 P.yz / P.xz / P.xy，再乘 UVScale。"""
    g = Graph(PART_MASTER)
    lp = g.node("LocalPosition", -2600, 0)
    axes = []
    for i, v in enumerate(((1, 0, 0), (0, 1, 0), (0, 0, 1))):
        c = g.node("Constant3Vector", -2600, 200 + i * 120, constant=E.LinearColor(v[0], v[1], v[2], 1))
        t = g.node("Transform", -2400, 200 + i * 120, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                   transform_type=E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        g.link(c, "", t, "")
        ln = g.node("Length", -2200, 200 + i * 120)
        g.link(t, "", ln, "")
        axes.append(ln)
    sxy = g.op("AppendVector", -2050, 220, axes[0], axes[1])
    scale = g.op("AppendVector", -1900, 260, sxy, axes[2])
    p = g.op("Multiply", -1750, 60, lp, scale)
    pm = g.node("Multiply", -1600, 60, const_b=0.01)
    g.link(p, "", pm, "A")
    nws = g.node("VertexNormalWS", -2600, 600)
    nl = g.node("Transform", -2400, 600, transform_source_type=E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                transform_type=E.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    g.link(nws, "", nl, "")
    tri = g.node("Custom", -1400, 200)
    tri.set_editor_property("output_type", E.CustomMaterialOutputType.CMOT_FLOAT2)
    tri.set_editor_property("description", "LocalTriplanarUV")
    pins = []
    for n in ("P", "N"):
        pin = E.CustomInput()
        pin.set_editor_property("input_name", n)
        pins.append(pin)
    tri.set_editor_property("inputs", pins)
    tri.set_editor_property("code", "float3 a = abs(N);\n"
                                    "if (a.x >= a.y && a.x >= a.z) return P.yz;\n"
                                    "if (a.y >= a.z) return P.xz;\n"
                                    "return P.xy;")
    g.link(pm, "", tri, "P")
    g.link(nl, "", tri, "N")
    coord = g.op("Multiply", -1250, 0, tri, g.scalar("UVScale", 1.0, -1450, 400))
    furniture_surface(g, coord)
    g.save()
    return g.m


def furniture_surface(g, coord):
    """M_Furniture 的表面公式(Tools/Internal/Furniture/import_furniture.py 的 build_master)。"""
    base = []
    for i, (pname, stype, default) in enumerate((("BaseColorTexture", "SAMPLERTYPE_COLOR", "T_Oak_D"), ("NormalTexture", "SAMPLERTYPE_NORMAL", "T_Oak_N"), ("ORMTexture", "SAMPLERTYPE_MASKS", "T_Oak_ORM"))):
        s = g.node("TextureSampleParameter2D", -1050, i * 260, parameter_name=pname, texture=eal.load_asset(room_tex(default)), sampler_type=getattr(E.MaterialSamplerType, stype))
        g.link(coord, "", s, "UVs")
        base.append(s)
    d, n, orm = base
    vc = g.node("VertexColor", -1050, 820)
    tint = g.node("VectorParameter", -1050, -200, parameter_name="Tint", default_value=E.LinearColor(1, 1, 1, 1))
    color = g.op("Multiply", -780, -60, d, tint, "RGB", "")
    wear = g.node("Saturate", -560, 180)
    g.link(g.op("Multiply", -700, 180, vc, g.scalar("Wear", 0.0, -900, 1000), "G"), "", wear, "")
    worn = g.node("LinearInterpolate", -400, -60)
    light = g.node("LinearInterpolate", -580, 20, const_b=0.55, const_alpha=0.45)
    g.link(color, "", light, "A")
    g.link(color, "", worn, "A")
    g.link(light, "", worn, "B")
    g.link(wear, "", worn, "Alpha")
    dark = g.node("LinearInterpolate", -580, 320, const_a=1.0)
    g.link(vc, "R", dark, "B")
    g.link(g.scalar("AOTint", 0.45, -800, 420), "", dark, "Alpha")
    final = g.op("Multiply", -220, 0, worn, dark)
    g.out(final, "", "MP_BASE_COLOR")
    g.out(orm, "B", "MP_METALLIC")
    rough = g.op("Add", -380, 520, g.op("Multiply", -560, 520, orm, g.scalar("RoughMul", 1.0, -800, 560), "G"), g.scalar("RoughAdd", 0.0, -560, 660))
    sat = g.node("Saturate", -220, 520)
    g.link(rough, "", sat, "")
    g.out(sat, "", "MP_ROUGHNESS")
    g.out(g.op("Multiply", -380, 760, orm, vc, "R", "R"), "", "MP_AMBIENT_OCCLUSION")
    flat = g.node("LinearInterpolate", -380, 900)
    g.link(g.node("Constant3Vector", -620, 900, constant=E.LinearColor(0, 0, 1, 1)), "", flat, "A")
    g.link(n, "RGB", flat, "B")
    g.link(g.scalar("NormalStrength", 1.0, -620, 1040), "", flat, "Alpha")
    g.out(flat, "", "MP_NORMAL")
    g.out(g.op("Multiply", -220, 1180, color, g.scalar("Emissive", 0.0, -420, 1260)), "", "MP_EMISSIVE_COLOR")


def build_lamp_master():
    """红绿灯灯片(当前 /Game/Asset/Core/Roadnet/Traffic/M_TrafficLamp)：灭的时候是暗的灯色，亮的时候发光。"""
    g = Graph(LAMP_MASTER)
    color = g.node("VectorParameter", -600, 0, parameter_name="LampColor", default_value=E.LinearColor(1, 1, 1, 1))
    base = g.node("Multiply", -300, 0, const_b=0.12)
    g.link(color, "", base, "A")
    g.out(base, "", "MP_BASE_COLOR")
    g.out(g.node("Constant", -300, 150, r=0.25), "", "MP_ROUGHNESS")
    lit = g.node("LinearInterpolate", -400, 300)
    g.link(g.scalar("OffIntensity", 0.0, -650, 280), "", lit, "A")
    g.link(g.scalar("OnIntensity", 100.0, -650, 360), "", lit, "B")
    g.link(g.node("PerInstanceCustomData", -650, 440, data_index=0), "", lit, "Alpha")
    g.out(g.op("Multiply", -200, 300, color, lit), "", "MP_EMISSIVE_COLOR")
    g.save(ism=True, nanite=False)
    return g.m


def build_glass_master():
    g = Graph(GLASS_MASTER)
    g.m.set_editor_property("blend_mode", E.BlendMode.BLEND_TRANSLUCENT)
    g.m.set_editor_property("translucency_lighting_mode", E.TranslucencyLightingMode.TLM_SURFACE)
    g.m.set_editor_property("two_sided", True)
    tint = g.node("VectorParameter", -600, 0, parameter_name="Tint", default_value=E.LinearColor(0.35, 0.45, 0.5, 1))
    g.out(tint, "", "MP_BASE_COLOR")
    g.out(g.node("Constant", -300, 150, r=0.06), "", "MP_ROUGHNESS")
    g.out(g.node("Constant", -300, 230, r=0.9), "", "MP_SPECULAR")
    # 斜着看更不透明(反光更强)
    fres = g.node("Fresnel", -600, 320, exponent=3.0, base_reflect_fraction=0.04)
    opac = g.node("LinearInterpolate", -300, 320)
    g.link(g.scalar("Opacity", 0.28, -600, 480), "", opac, "A")
    g.link(g.scalar("GlancingOpacity", 0.85, -600, 560), "", opac, "B")
    g.link(fres, "", opac, "Alpha")
    g.out(opac, "", "MP_OPACITY")
    g.m.set_editor_property("used_with_skeletal_mesh", True)
    g.save(ism=True, nanite=False)
    return g.m


def build_glow_master():
    g = Graph(GLOW_MASTER)
    color = g.node("VectorParameter", -600, 0, parameter_name="Color", default_value=E.LinearColor(1, 0.9, 0.7, 1))
    base = g.node("Multiply", -300, 0, const_b=0.6)
    g.link(color, "", base, "A")
    g.out(base, "", "MP_BASE_COLOR")
    g.out(g.node("Constant", -300, 150, r=0.3), "", "MP_ROUGHNESS")
    g.out(g.op("Multiply", -200, 300, color, g.scalar("EmissiveStrength", 0.0, -600, 300)), "", "MP_EMISSIVE_COLOR")
    g.save(ism=True, nanite=True)
    return g.m


def build_window_master():
    """窗玻璃：表面和镂空同家具玻璃 M_FurnitureGlass，另外按房间灯的亮度发光(逐实例数据，ForeverBuildingFrameworkComponent 写)：
    5=这扇窗的房间灯亮度0~1，6=每扇窗固定的随机数0~1(明暗、色温、拉不拉窗帘)。窗户上亮下暗(顶点色B=离窗底的高度)；
    拉着窗帘的整面更不透明，有竖褶。离得近时玻璃几乎不发光，直接看见屋里。"""
    g = Graph(WINDOW_MASTER)
    uv = g.node("TextureCoordinate", -1500, 0)
    furniture_surface(g, g.op("Multiply", -1300, 0, uv, g.scalar("UVScale", 1.0, -1500, 120)))

    def custom(name, kind, code, inputs, x, y):
        n = g.node("Custom", x, y)
        n.set_editor_property("output_type", getattr(E.CustomMaterialOutputType, kind))
        n.set_editor_property("description", name)
        pins = []
        for pin_name, _ in inputs:
            pin = E.CustomInput()
            pin.set_editor_property("input_name", pin_name)
            pins.append(pin)
        n.set_editor_property("inputs", pins)
        n.set_editor_property("code", code)
        for pin_name, (source, out) in inputs:
            g.link(source, out, n, pin_name)
        return n
    light = g.node("PerInstanceCustomData", -1500, 1500, data_index=5, const_default_value=0.0)
    seed = g.node("PerInstanceCustomData", -1500, 1600, data_index=6, const_default_value=0.0)
    dist = g.node("PixelDepth", -1500, 1700)
    near = custom("Nearness", "CMOT_FLOAT1", "return saturate((Depth - Near) / max(Far - Near, 1.0));",
                  [("Depth", (dist, "")), ("Near", (g.scalar("GlowNear", 1500.0, -1750, 1750), "")), ("Far", (g.scalar("GlowFar", 4000.0, -1750, 1850), ""))], -1200, 1700)
    curtain = custom("Curtain", "CMOT_FLOAT1", "return frac(Seed * 17.31) < Share ? 1.0 : 0.0;",
                     [("Seed", (seed, "")), ("Share", (g.scalar("CurtainShare", 0.35, -1750, 1950), ""))], -1200, 1850)
    glow = custom("WindowGlow", "CMOT_FLOAT3",
                  "float3 open = LitColor * lerp(0.45, 1.0, smoothstep(0.0, 1.0, Height));\n"
                  "float folds = 0.82 + 0.18 * sin(P.x * 0.42 + Seed * 40.0) * sin(P.x * 0.17 + Seed * 90.0);\n"
                  "float3 drawn = LitColor * float3(1.0, 0.80, 0.58) * (0.38 + 0.22 * Height) * folds;\n"
                  "float level = 0.55 + 0.45 * frac(Seed * 7.77);\n"
                  "float3 tone = lerp(float3(1, 1, 1), float3(0.86, 0.98, 1.22), frac(Seed * 3.13) * 0.6);\n"
                  "return lerp(open, drawn, Curtain) * tone * level * Nits * Light * lerp(NearShare, 1.0, Distance);",
                  [("LitColor", (g.node("VectorParameter", -1750, 2050, parameter_name="LitColor", default_value=E.LinearColor(1, 0.6, 0.3, 1)), "")),
                   ("Height", (g.node("VertexColor", -1750, 2200), "B")), ("P", (g.node("LocalPosition", -1750, 2300), "")), ("Seed", (seed, "")), ("Curtain", (curtain, "")),
                   ("Nits", (g.scalar("LitNits", 4.2, -1750, 2400), "")), ("Light", (light, "")), ("NearShare", (g.scalar("NearShare", 0.4, -1750, 2500), "")), ("Distance", (near, ""))], -800, 2000)
    g.out(glow, "", "MP_EMISSIVE_COLOR")
    g.m.set_editor_property("blend_mode", E.BlendMode.BLEND_MASKED)
    g.m.set_editor_property("dither_opacity_mask", False)
    # 抖动噪声同 M_FurnitureGlass(原因见 Furniture/import_furniture.py)；亮灯时远处的玻璃挡住屋里(远处没有室内几何)，拉窗帘的近处也不透明。
    # 天气组件从一千米外正上方拍的那张遮挡深度图(见 ForeverWeatherFrameworkComponent.md)里玻璃整片挡住，雨雪才进不了屋。
    # 只看"正交"不行：方向光的阴影也是正交投影，那是阴影通道(GetShadowReplaceState，Nanite 的阴影也认)，保持抖动，阳光照旧透进来；
    # Lumen 抓表面缓存也是正交的，但离物体很近，靠"离相机 300 米以上"排除(距离用世界坐标算：PixelDepth 在这种拍摄里取不到对的值)。
    # 打碎后的发光假窗 Opacity=0，不挡。
    mask = custom("FrameDither", "CMOT_FLOAT1",
                  "float away = dot(GetTranslatedWorldPosition(Parameters) - ResolvedView.TranslatedWorldCameraOrigin, ResolvedView.ViewForward);\n"
                  "if (Alpha > 0.01 && !GetShadowReplaceState() && ResolvedView.ViewToClip[3][3] >= 1.0 && away > 30000.0) return 1.0;\n"
                  "float a = lerp(Alpha, 0.9, Light * max(Distance, Curtain * 0.8));\n"
                  "float2 p = floor(Parameters.SvPosition.xy) + 5.588238 * float(View.StateFrameIndex % 64);\n"
                  "float n = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));\nreturn n < a ? 1.0 : 0.0;",
                  [("Alpha", (g.scalar("Opacity", 0.3, -1200, 2300), "")), ("Light", (light, "")), ("Distance", (near, "")), ("Curtain", (curtain, ""))], -800, 2300)
    g.out(mask, "", "MP_OPACITY_MASK")
    g.m.set_editor_property("opacity_mask_clip_value", 0.5)
    g.save()
    return g.m


def build_wind_collection():
    if eal.does_asset_exist(WIND_MPC):
        return eal.load_asset(WIND_MPC)
    folder, name = WIND_MPC.rsplit("/", 1)
    mpc = tools.create_asset(name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars = []
    for pname, value in (("WindPhase", 0.0), ("WindStrength", 0.0)):
        sp = unreal.CollectionScalarParameter()
        sp.set_editor_property("parameter_name", pname)
        sp.set_editor_property("default_value", value)
        scalars.append(sp)
    vp = unreal.CollectionVectorParameter()
    vp.set_editor_property("parameter_name", "WindDirection")
    vp.set_editor_property("default_value", E.LinearColor(1, 0, 0, 0))
    mpc.set_editor_property("scalar_parameters", scalars)
    mpc.set_editor_property("vector_parameters", [vp])
    eal.save_loaded_asset(mpc, False)
    return mpc


def build_foliage_master():
    """植物：表面同家具；双面；World Position Offset = 风向 × (sin(相位 + 每棵随机) + 0.25·sin(1.7·相位 + 每棵随机')) × 风力(厘米)
    × saturate(离根高度 / SwayHeight)²。整棵树用同一个相位，只按离根高度的平方加权：树根不动、越高摆得越大，整株一起弯，不会扭。
    (2026-12-18 改：原来相位里混了顶点的世界坐标，同一棵树上下左右相位不同，看起来在乱变形。)
    根的世界高度是植被系统写的逐实例数据 0(ForeverVegetationFrameworkComponent)；SwayHeight 默认 800 厘米(8 米的树梢摆幅=风力)，
    一两米高的作物和草几乎不动。风的三个参数读 MPC_Wind。"""
    mpc = build_wind_collection()
    g = Graph(FOLIAGE_MASTER)
    g.m.set_editor_property("two_sided", True)
    uv = g.node("TextureCoordinate", -1500, 0)
    coord = g.op("Multiply", -1300, 0, uv, g.scalar("UVScale", 1.0, -1500, 120))
    furniture_surface(g, coord)
    params = {}
    for i, pname in enumerate(("WindPhase", "WindStrength", "WindDirection")):
        params[pname] = g.node("CollectionParameter", -1500, 1400 + i * 120, collection=mpc, parameter_name=pname)
    sway = g.node("Custom", -900, 1400)
    sway.set_editor_property("output_type", E.CustomMaterialOutputType.CMOT_FLOAT3)
    sway.set_editor_property("description", "WindSway")
    pins = []
    for n in ("P", "Phase", "Strength", "Dir", "Height", "Rand", "RootZ"):
        pin = E.CustomInput()
        pin.set_editor_property("input_name", n)
        pins.append(pin)
    sway.set_editor_property("inputs", pins)
    sway.set_editor_property("code", "float w = saturate((P.z - RootZ) / max(Height, 1.0));\n"
                                     "w *= w;\n"
                                     "float a = sin(Phase + Rand * 6.2832) + 0.25 * sin(Phase * 1.7 + Rand * 3.7);\n"
                                     "return float3(Dir.xy * a, 0) * Strength * w;")
    g.link(g.node("WorldPosition", -1500, 1300), "", sway, "P")
    g.link(params["WindPhase"], "", sway, "Phase")
    g.link(params["WindStrength"], "", sway, "Strength")
    g.link(params["WindDirection"], "", sway, "Dir")
    g.link(g.scalar("SwayHeight", 800.0, -1500, 1800), "", sway, "Height")
    g.link(g.node("PerInstanceRandom", -1500, 1900), "", sway, "Rand")
    g.link(g.node("PerInstanceCustomData", -1500, 2000, data_index=0, const_default_value=0.0), "", sway, "RootZ")
    g.out(sway, "", "MP_WORLD_POSITION_OFFSET")
    g.save(ism=True, nanite=True)
    return g.m


TREE_WIND = """
float t = Phase;
float2 dir = normalize(Dir.xy + float2(1e-4, 0.0));
float2 side = float2(-dir.y, dir.x);
// 阵风：强弱随时间变，并沿风向一波一波扫过去(每 60 多米一个波)，一排树依次摆
float gp = dot(P.xy, dir) * 0.00016;
float gust = 0.62 + 0.26 * sin(t * 0.31 - gp * 6.2832 + Rand * 1.7) + 0.18 * sin(t * 0.73 - gp * 14.0 + 2.1);
float amp = Strength * max(gust, 0.12);
float hz = max(P.z - RootZ, 0.0);
// 第一层 整树弯：离地越高越大，顺风偏着摆(不是对称来回)，每棵树一个相位
float hw = pow(saturate(hz / Height), 1.5);
float r0 = Rand * 6.2832;
float lean = 0.45 + 0.40 * sin(t * 0.83 + r0) + 0.22 * sin(t * 1.57 + r0 * 2.3);
float3 off = float3(dir * lean + side * 0.28 * sin(t * 0.67 + r0 * 3.1), 0.0) * amp * 0.5 * hw;
// 第二层 大枝摆：同一根大枝上的点相位相同(Wp)，离枝根越远越大(Wb)，左右晃加上下点头
float bp = Wp * 6.2832;
float wbp = pow(Wb, 1.3);
float b1 = sin(t * 2.7 + bp) + 0.45 * sin(t * 4.3 + bp * 1.7);
float b2 = sin(t * 2.1 + bp * 2.3 + 1.0);
off += float3(dir * (0.25 + 0.5 * b1) + side * 0.4 * b2, 0.38 * b1) * amp * BranchAmp * wbp;
// 垂条(柳条)：像钟摆，越往下摆得越大，摆动沿垂条往下传
float whp = pow(Wh, 1.3);
off += float3(dir * (0.7 + sin(t * 2.11 + bp * 3.0 - Wh * 2.6)) + side * 0.6 * sin(t * 1.709 + bp * 2.43 - Wh * 2.1 + 1.7), 0.0) * amp * HangAmp * whp;
// 第三层 叶片抖：只有叶片(L.x)，每片叶一个相位(L.y)，快而小
float lp = L.y * 6.2832;
float fl = 0.6 * sin(t * 12.3 + lp) + 0.4 * sin(t * 19.7 + lp * 1.9);
float3 ld = normalize(float3(cos(lp * 3.0), sin(lp * 5.0), cos(lp * 7.0) * 0.8 + 0.2));
off += ld * fl * L.x * LeafAmp * saturate(Strength / 60.0) * (0.5 + gust);
// 弯的时候顺带往下压一点，树干不被拉长
off.z -= dot(off.xy, off.xy) / (2.0 * max(hz, 60.0));
return off;
"""


def build_tree_master():
    """树(treelib.py)：表面同家具；双面；高光压低(Specular 默认 0.2，叶子的粗糙度在材质实例里拉到 0.9 以上)。
    World Position Offset 是三层风摆 + 阵风，代码见上面的 TREE_WIND。每个顶点的数据来自建模(make_props.py 的 tree_data)：
    顶点色 G=枝权重、B=垂条权重、A=枝相位，第二套 UV=(叶权重, 叶相位)；顶点色 R 仍是遮蔽。
    风的三个参数读 MPC_Wind(植被系统每帧写)：相位里用到的倍数都只有三位小数以内，相位在 2000π 处折回时不会跳。
    Height=整树弯的参考高度(厘米，10 米的树梢摆满)；BranchAmp/HangAmp=大枝、垂条相对风力的摆幅；LeafAmp=叶片抖的幅度(厘米)。"""
    mpc = build_wind_collection()
    g = Graph(TREE_MASTER)
    g.m.set_editor_property("two_sided", True)
    uv = g.node("TextureCoordinate", -1500, 0)
    coord = g.op("Multiply", -1300, 0, uv, g.scalar("UVScale", 1.0, -1500, 120))
    furniture_surface(g, coord)
    # 2026-12-26：叶片的 F0 反射再压低到 0。之前 0.2 在逆光/高阳光角度会把成片叶面直接反射成白色，
    # 粗糙度 0.75 以上也压不住；树叶只保留漫反射和 AO。树皮同为 M_Tree，也一起去掉镜面高光。
    g.out(g.scalar("Specular", 0.0, -420, 1400), "", "MP_SPECULAR")
    sway = g.node("Custom", -900, 1700)
    sway.set_editor_property("output_type", E.CustomMaterialOutputType.CMOT_FLOAT3)
    sway.set_editor_property("description", "TreeWind")
    names = ("P", "Phase", "Strength", "Dir", "Rand", "RootZ", "Wb", "Wh", "Wp", "L", "Height", "BranchAmp", "HangAmp", "LeafAmp")
    pins = []
    for n in names:
        pin = E.CustomInput()
        pin.set_editor_property("input_name", n)
        pins.append(pin)
    sway.set_editor_property("inputs", pins)
    sway.set_editor_property("code", TREE_WIND.strip())
    g.link(g.node("WorldPosition", -1500, 1500), "", sway, "P")
    for i, pname in enumerate(("WindPhase", "WindStrength", "WindDirection")):
        g.link(g.node("CollectionParameter", -1500, 1600 + i * 120, collection=mpc, parameter_name=pname), "", sway, ("Phase", "Strength", "Dir")[i])
    g.link(g.node("PerInstanceRandom", -1500, 2000), "", sway, "Rand")
    g.link(g.node("PerInstanceCustomData", -1500, 2100, data_index=0, const_default_value=0.0), "", sway, "RootZ")
    vc = g.node("VertexColor", -1500, 2250)
    for out, pin in (("G", "Wb"), ("B", "Wh"), ("A", "Wp")):
        g.link(vc, out, sway, pin)
    g.link(g.node("TextureCoordinate", -1500, 2500, coordinate_index=1), "", sway, "L")
    for i, (pname, value) in enumerate((("Height", 1000.0), ("BranchAmp", 0.35), ("HangAmp", 0.9), ("LeafAmp", 1.6))):
        g.link(g.scalar(pname, value, -1500, 2650 + i * 120), "", sway, pname)
    g.out(sway, "", "MP_WORLD_POSITION_OFFSET")
    g.save(ism=True, nanite=True)
    return g.m


# -------------------------------------------------------------------- 载具合并材质(见 packed.py)
PACKED_DIR = "/Game/Asset/Basic/Vehicle/Material"
PACKED_ARRAY_SIZE = 512     # 贴图数组的烘焙上限：载具在屏幕上不大，平铺贴图每米 512 像素够用


def ensure_textures(sets):
    """编号表里的贴图套在 ROOM_TEX 里没有的先导入(同 do_textures)。"""
    files = []
    for s in sets:
        for k in ("D", "N", "ORM"):
            if not eal.does_asset_exist(room_tex("T_%s_%s" % (s, k))):
                files.append((os.path.join(TEX_SRC, "T_%s_%s.png" % (s, k)), "T_%s_%s" % (s, k)))
    if files:
        import_room_files(files)
        for _, name in files:
            t = eal.load_asset(room_tex(name))
            kind = name.rsplit("_", 1)[1]
            t.set_editor_property("srgb", kind == "D")
            t.set_editor_property("compression_settings", {"D": E.TextureCompressionSettings.TC_DEFAULT, "N": E.TextureCompressionSettings.TC_NORMALMAP, "ORM": E.TextureCompressionSettings.TC_MASKS}[kind])
            t.set_editor_property("lod_group", E.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else E.TextureGroup.TEXTUREGROUP_WORLD)
            eal.save_loaded_asset(t, False)


def packed_table(palette):
    """每个合并材质三行 float4：(颜色 rgb, 贴图层)、(RoughMul, RoughAdd, NormalStrength, Wear)、(UVScale, Emissive, 0, 0)。
    数值和 do_materials 给普通材质实例写的参数完全一样(同一个家具表面公式)。"""
    rows = []
    for name in palette["materials"]:
        s = spec(name)
        info = tex_info.get(s["tex"], {"size": 1.0, "mean": 1.0})
        tint = [v / info["mean"] for v in lin(s["tint"])]
        layer = palette["textures"].index(s["tex"])
        rows.append((tint[0], tint[1], tint[2], float(layer)))
        rows.append((s.get("rough", 1.0), s.get("rough_add", 0.0), s.get("normal", 1.0), s.get("wear", 0.0)))
        rows.append((1.0 / info["size"], s.get("emissive", 0.0) * EMISSIVE_NITS, 0.0, 0.0))
    return rows


def build_vehicle_packed():
    palette = packed.load()
    if not palette["materials"]:
        log("packed palette empty, skipped")
        return
    ensure_textures(palette["textures"])
    arrays = {}
    for k in ("D", "N", "ORM"):
        texs = [eal.load_asset(room_tex("T_%s_%s" % (s, k))) for s in palette["textures"]]
        path = "%s/TA_VehiclePacked_%s" % (PACKED_DIR, k)
        arrays[k] = unreal.ForeverAssetTools.build_texture_array(path, texs, PACKED_ARRAY_SIZE)
        if arrays[k] is None:
            raise RuntimeError("texture array failed: " + path)
    rows = packed_table(palette)
    n = len(palette["materials"])
    g = Graph(packed.PACKED_MASTER)
    uv0 = g.node("TextureCoordinate", -2200, 0, coordinate_index=0)
    uv1 = g.node("TextureCoordinate", -2200, 300, coordinate_index=1)

    def table(row, y, label):
        """Custom 节点：按 UV1.x 的编号查参数表的第 row 行(float4)。"""
        c = g.node("Custom", -1900, y)
        c.set_editor_property("output_type", E.CustomMaterialOutputType.CMOT_FLOAT4)
        c.set_editor_property("description", label)
        pin = E.CustomInput()
        pin.set_editor_property("input_name", "Id")
        c.set_editor_property("inputs", [pin])
        values = ",".join("float4(%.6f,%.6f,%.6f,%.6f)" % rows[i * 3 + row] for i in range(n))
        c.set_editor_property("code", "static const float4 T[%d] = {%s};\nreturn T[clamp((int)round(Id.x), 0, %d)];" % (n, values, n - 1))
        g.link(uv1, "", c, "Id")
        return c

    def mask(src, channels, x, y):
        m = g.node("ComponentMask", x, y, **{c: (c in channels) for c in ("r", "g", "b", "a")})
        g.link(src, "", m, "")
        return m
    p0, p1, p2 = table(0, 300, "PackedColorLayer"), table(1, 600, "PackedRough"), table(2, 900, "PackedScaleEmissive")
    coord = g.op("Multiply", -1600, 0, uv0, mask(p2, "r", -1700, 900))
    coord3 = g.op("AppendVector", -1450, 0, coord, mask(p0, "a", -1700, 300))
    samples = {}
    for i, (k, stype) in enumerate((("D", "SAMPLERTYPE_COLOR"), ("N", "SAMPLERTYPE_NORMAL"), ("ORM", "SAMPLERTYPE_MASKS"))):
        s = g.node("TextureSample", -1200, i * 260, texture=arrays[k], sampler_type=getattr(E.MaterialSamplerType, stype))
        g.link(coord3, "", s, "UVs")
        samples[k] = s
    d, nmap, orm = samples["D"], samples["N"], samples["ORM"]
    vc = g.node("VertexColor", -1200, 820)
    # 下面是家具主材质 furniture_surface 的同一个公式，参数从表里来
    color = g.op("Multiply", -900, -60, d, mask(p0, "rgb", -1100, -200), "RGB", "")
    wear = g.node("Saturate", -680, 180)
    g.link(g.op("Multiply", -820, 180, vc, mask(p1, "a", -1000, 600), "G"), "", wear, "")
    worn = g.node("LinearInterpolate", -520, -60)
    light = g.node("LinearInterpolate", -700, 20, const_b=0.55, const_alpha=0.45)
    g.link(color, "", light, "A")
    g.link(color, "", worn, "A")
    g.link(light, "", worn, "B")
    g.link(wear, "", worn, "Alpha")
    dark = g.node("LinearInterpolate", -700, 320, const_a=1.0, const_alpha=0.45)
    g.link(vc, "R", dark, "B")
    # BaseColor 参数乘 0 接进来：画面不用它，只让它留在参数表里，流式渐显渐隐(UE 的 UStreamFadeMaterials)按名字认出每辆车的大致颜色。
    fade_color = g.node("Multiply", -500, -260, const_b=0.0)
    g.link(g.node("VectorParameter", -700, -260, parameter_name="BaseColor", default_value=E.LinearColor(0.35, 0.35, 0.35, 1)), "RGB", fade_color, "A")
    g.out(g.op("Add", -200, 0, g.op("Multiply", -340, 0, worn, dark), fade_color), "", "MP_BASE_COLOR")
    g.out(orm, "B", "MP_METALLIC")
    rough = g.op("Add", -500, 520, g.op("Multiply", -680, 520, orm, mask(p1, "r", -900, 560), "G"), mask(p1, "g", -900, 660))
    sat = g.node("Saturate", -340, 520)
    g.link(rough, "", sat, "")
    g.out(sat, "", "MP_ROUGHNESS")
    g.out(g.op("Multiply", -500, 760, orm, vc, "R", "R"), "", "MP_AMBIENT_OCCLUSION")
    flat = g.node("LinearInterpolate", -500, 900)
    g.link(g.node("Constant3Vector", -740, 900, constant=E.LinearColor(0, 0, 1, 1)), "", flat, "A")
    g.link(nmap, "RGB", flat, "B")
    g.link(mask(p1, "b", -740, 1040), "", flat, "Alpha")
    g.out(flat, "", "MP_NORMAL")
    g.out(g.op("Multiply", -340, 1180, color, mask(p2, "g", -540, 1260)), "", "MP_EMISSIVE_COLOR")
    g.m.set_editor_property("used_with_skeletal_mesh", True)
    g.save(ism=False, nanite=True)
    log("packed master: %d materials, %d texture layers" % (n, len(palette["textures"])))


def test_masters():
    """Sample 插件里自己的一份家具主材质(M_Furniture、M_FurnitureGlass，节点图用 Furniture/import_furniture.py 的 build_master 现建)和车灯材质。"""
    for d in (ROOM_MAT, ROOM_TEX):
        eal.make_directory(d)
    files = [(os.path.join(TEX_SRC, "T_Oak_%s.png" % k), "T_Oak_" + k) for k in ("D", "N", "ORM") if not eal.does_asset_exist(room_tex("T_Oak_" + k))]
    if files:                                                # 主材质的默认贴图
        import_room_files(files)
        for _, name in files:
            t = eal.load_asset(room_tex(name))
            kind = name.rsplit("_", 1)[1]
            t.set_editor_property("srgb", kind == "D")
            t.set_editor_property("compression_settings", {"D": E.TextureCompressionSettings.TC_DEFAULT, "N": E.TextureCompressionSettings.TC_NORMALMAP, "ORM": E.TextureCompressionSettings.TC_MASKS}[kind])
            eal.save_loaded_asset(t, False)
    src = open(os.path.join(HERE, "..", "Furniture", "import_furniture.py"), encoding="utf-8").read()
    a = src.index("def build_master(name, glass):")
    scope = dict(MATERIAL_DIR=ROOM_MAT, TEXTURE_DIR=ROOM_TEX, eal=eal, mel=mel, tools=tools, unreal=unreal, log=log)
    exec(src[a:src.index("\ndef ", a + 10)], scope)
    for name, glass in (("M_Furniture", False), ("M_FurnitureGlass", True)):
        if not eal.does_asset_exist(ROOM_MAT + "/" + name):
            scope["build_master"](name, glass)
            log("built " + ROOM_MAT + "/" + name)
    # 车灯：主材质和用到的实例各拷一份，实例改挂到插件里的主材质上
    lamp_dir, lamp_master = "/Game/Asset/Core/Vehicle/Material", ROOM_MAT + "/M_VehicleLamp"
    if not eal.does_asset_exist(lamp_master):
        eal.duplicate_asset(lamp_dir + "/M_VehicleLamp", lamp_master)
        eal.save_asset(lamp_master, False)
    for name in ("MI_VehicleLamp_Head", "MI_VehicleLamp_Tail", "MI_VehicleLamp_Red", "MI_VehicleLamp_Green"):
        if not eal.does_asset_exist(ROOM_MAT + "/" + name) and eal.does_asset_exist(lamp_dir + "/" + name):
            mi = eal.duplicate_asset(lamp_dir + "/" + name, ROOM_MAT + "/" + name)
            mel.set_material_instance_parent(mi, eal.load_asset(lamp_master))
            mel.update_material_instance(mi)
            eal.save_loaded_asset(mi, False)


def do_masters():
    if SAMPLE_PROJECT:
        test_masters()
    # 主材质已经存在就不重建：M_BuildingPart 被组件默认楼梯网格、M_TrafficLamp 被红绿灯元素在构造函数里间接引用，
    # 编辑器进程里是常驻对象，清空节点会断言崩溃。真要改主材质：设 PROPS_REBUILD_MASTERS=1，并且先把那两处默认资产的
    # ConstructorHelpers 改成运行时加载(同 ForeverRoadnetFrameworkComponent::GenerateRoadnet 的做法)。
    # PROPS_REBUILD_MASTERS=<主材质名字的一部分>(比如 M_Foliage)只重建名字里带它的那几个。
    token = os.environ.get("PROPS_REBUILD_MASTERS", "")
    rebuild = token == "1"
    wanted = [(GLASS_MASTER, build_glass_master), (TREE_MASTER, build_tree_master)]
    if not SAMPLE_PROJECT:                                     # Sample 插件只要玻璃主材质(路灯发光、植物用不上)
        wanted = [(PART_MASTER, build_part_master), (LAMP_MASTER, build_lamp_master)] + wanted + [(GLOW_MASTER, build_glow_master), (WINDOW_MASTER, build_window_master), (FOLIAGE_MASTER, build_foliage_master)]
    for path, fn in wanted:
        if rebuild or (token not in ("", "0", "1") and token.lower() in path.lower()) or not eal.does_asset_exist(path):
            fn()
        else:
            log("master exists, skipped " + path)
    if not SAMPLE_PROJECT and token in ("", "0", "1"):
        build_vehicle_packed()       # 每次都重建：编号表可能加了新材质；它没被任何构造函数引用，清空节点是安全的。只点名重建某个主材质时不碰它
    # 骨骼网格(门、载具)也用家具主材质：补上"用于骨骼网格"
    for name in ("M_Furniture", "M_FurnitureGlass"):
        furn = eal.load_asset(room_mat(name))
        if furn and not furn.get_editor_property("used_with_skeletal_mesh"):
            furn.set_editor_property("used_with_skeletal_mesh", True)
            mel.recompile_material(furn)
            eal.save_loaded_asset(furn, False)
    log("masters ok")


# -------------------------------------------------------------------- 贴图和材质实例
def do_textures():
    sets = {(spec(m)["tex"], bool(spec(m).get("atlas"))) for k, m in used() if m not in EXISTING and m not in LAMPS and m not in GLASS and m not in GLOW}
    files = []
    for s, atlas in sorted(sets):
        for k in (("D",) if atlas else ("D", "N", "ORM")):  # 图集(屏幕、印刷品)只有底色，法线和ORM借Gloss
            if not eal.does_asset_exist(room_tex("T_%s_%s" % (s, k))):
                files.append((os.path.join(TEX_SRC, "T_%s_%s.png" % (s, k)), "T_%s_%s" % (s, k)))
    if files:
        import_room_files(files)
        for _, name in files:
            t = eal.load_asset(room_tex(name))
            kind = name.rsplit("_", 1)[1]
            t.set_editor_property("srgb", kind == "D")
            t.set_editor_property("compression_settings", {"D": E.TextureCompressionSettings.TC_DEFAULT, "N": E.TextureCompressionSettings.TC_NORMALMAP, "ORM": E.TextureCompressionSettings.TC_MASKS}[kind])
            t.set_editor_property("lod_group", E.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else E.TextureGroup.TEXTUREGROUP_WORLD)
            eal.save_loaded_asset(t, False)
    log("textures imported %d" % len(files))


def mi_path(kind, name):
    if name in EXISTING:
        return EXISTING[name]
    _, folder, prefix = KINDS[kind]
    if name in LAMPS:
        return full_content("%s/MI_TrafficLamp_%s" % (folder, name[4:]))
    return full_content("%s/%s%s" % (folder, prefix, name))


def new_mi(path):
    folder, name = path.rsplit("/", 1)
    return eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())


def do_materials():
    part_master = eal.load_asset(PART_MASTER)
    lamp_master = eal.load_asset(LAMP_MASTER)
    glass_master, glow_master, foliage_master = eal.load_asset(GLASS_MASTER), eal.load_asset(GLOW_MASTER), eal.load_asset(FOLIAGE_MASTER)
    tree_master = eal.load_asset(TREE_MASTER)
    furn, glass_m = eal.load_asset(room_mat("M_Furniture")), eal.load_asset(room_mat("M_FurnitureGlass"))
    n = 0
    for kind, name in used():
        if name in EXISTING:
            continue
        path = mi_path(kind, name)
        mi = new_mi(path)
        mel.clear_all_material_instance_parameters(mi)
        if name in LAMPS:
            mel.set_material_instance_parent(mi, lamp_master)
            c = LAMPS[name]
            mel.set_material_instance_vector_parameter_value(mi, "LampColor", unreal.LinearColor(c[0], c[1], c[2], 1))
        elif name in GLASS:
            mel.set_material_instance_parent(mi, glass_master)
            c = lin(hex3(GLASS[name]["tint"]))
            mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(c[0], c[1], c[2], 1))
            mel.set_material_instance_scalar_parameter_value(mi, "Opacity", GLASS[name]["opacity"])
            mel.set_material_instance_scalar_parameter_value(mi, "GlancingOpacity", GLASS[name]["glancing"])
        elif name in GLOW:
            mel.set_material_instance_parent(mi, glow_master)
            c = lin(hex3(GLOW[name]))
            mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(c[0], c[1], c[2], 1))
        else:
            s = spec(name)
            glass = s.get("glass") is not None
            master = {"part": part_master, "foliage": foliage_master, "tree": tree_master}.get(MASTER_OF[kind], furn)
            lit = s.get("lit") if glass else None
            mel.set_material_instance_parent(mi, eal.load_asset(WINDOW_MASTER) if lit else glass_m if glass else master)
            if lit:
                c = lin(hex3(lit))
                mel.set_material_instance_vector_parameter_value(mi, "LitColor", unreal.LinearColor(c[0], c[1], c[2], 1))
            tex, atlas = s["tex"], bool(s.get("atlas"))
            info = tex_info.get(tex, {"size": 1.0, "mean": 1.0})
            tint = [1.0, 1.0, 1.0] if atlas else [v / info["mean"] for v in lin(s["tint"])]
            mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
            for p, k in (("BaseColorTexture", "D"), ("NormalTexture", "N"), ("ORMTexture", "ORM")):
                mel.set_material_instance_texture_parameter_value(mi, p, eal.load_asset(room_tex("T_%s_%s" % (tex if k == "D" or not atlas else "Gloss", k))))
            values = {"UVScale": 1.0 / info["size"], "RoughMul": s.get("rough", 1.0), "RoughAdd": s.get("rough_add", 0.0),
                      "NormalStrength": s.get("normal", 1.0), "Wear": s.get("wear", 0.0), "Emissive": s.get("emissive", 0.0) * EMISSIVE_NITS}
            if atlas:                                       # 和 Furniture/import_furniture.py 的图集分支一致
                values.update(UVScale=1.0, RoughMul=0.0, RoughAdd=s.get("rough", 0.5), NormalStrength=0.0)
            if glass:
                values["Opacity"] = s["glass"]
            if lit:
                del values["Emissive"]       # 窗玻璃的发光只看房间灯
                if "curtain" in s:
                    values["CurtainShare"] = s["curtain"]      # 拉窗帘的比例(碎窗的发光假窗设0)
            for k, v in values.items():
                mel.set_material_instance_scalar_parameter_value(mi, k, v)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi, False)
        n += 1
    log("materials %d" % n)


# -------------------------------------------------------------------- 网格
def to_ue_rot(rot):
    rx, ry, rz = (math.radians(v) for v in rot)
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    ex = (cz * cy, sz * cy, -sy)
    ez = (cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx)
    return unreal.MathLibrary.make_rot_from_xz(unreal.Vector(ex[0], -ex[1], ex[2]), unreal.Vector(ez[0], -ez[1], ez[2]))


def apply_collision(mesh, info):
    boxes, capsules = [], []
    for h in info["collision"]:
        if h["kind"] == "box":
            e = unreal.KBoxElem()
            c, s = h["center"], h["size"]
            e.set_editor_property("center", unreal.Vector(c[0] * 100, -c[1] * 100, c[2] * 100))
            for k, v in zip("xyz", s):
                e.set_editor_property(k, v * 100)
            if any(abs(r) > 0.01 for r in h["rot"]):
                e.set_editor_property("rotation", to_ue_rot(h["rot"]))
            boxes.append(e)
        else:
            e = unreal.KSphylElem()
            p0 = unreal.Vector(h["p0"][0] * 100, -h["p0"][1] * 100, h["p0"][2] * 100)
            p1 = unreal.Vector(h["p1"][0] * 100, -h["p1"][1] * 100, h["p1"][2] * 100)
            e.set_editor_property("center", (p0 + p1) * 0.5)
            e.set_editor_property("rotation", unreal.MathLibrary.make_rot_from_z(p1 - p0))
            e.set_editor_property("radius", h["r"] * 100)
            e.set_editor_property("length", max(0.1, (p1 - p0).length() - 2 * h["r"] * 100))
            capsules.append(e)
    body = mesh.get_editor_property("body_setup")
    agg = body.get_editor_property("agg_geom")
    for k, v in (("box_elems", boxes), ("sphyl_elems", capsules), ("convex_elems", []), ("sphere_elems", [])):
        agg.set_editor_property(k, v)
    mesh.modify()
    body.modify()
    body.set_editor_property("agg_geom", agg)
    body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE if info["complex"] else unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)


def do_meshes():
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    names = [n for n in chosen() if not catalog[n].get("skeletal")]      # 骨骼网格由 import_rigs.py 导
    bad = []
    for start in range(0, len(names), 20):
        batch = names[start:start + 20]
        if eal.does_directory_exist(TEMP):
            eal.delete_directory(TEMP)
        import_files([(os.path.join(SRC, n + ".glb"), n) for n in batch], TEMP)
        for name in batch:
            info = catalog[name]
            mesh_dir = KINDS[info["kind"]][0]
            path, temp = full_content("%s/%s" % (mesh_dir, name)), "{0}/{1}/StaticMeshes/{1}".format(TEMP, name)
            if not eal.does_asset_exist(temp):
                bad.append(name + " (import)")
                continue
            if eal.does_asset_exist(path):
                eal.delete_asset(path)
            eal.rename_asset(temp, path)
            mesh = eal.load_asset(path)
            for i, slot in enumerate(mesh.static_materials):
                want = str(slot.material_slot_name)
                if want == packed.PACKED_SLOT:   # 合并槽：每个网格自己的材质实例(只多一个渐变用的 BaseColor，见 packed.py)
                    mi = packed.make_instance(full_content(KINDS[info["kind"]][1]), name, info.get("packed_area", {}))
                else:
                    mi = eal.load_asset(mi_path(info["kind"], want))
                if not mi:
                    bad.append("%s slot %s" % (name, want))
                else:
                    mesh.set_material(i, mi)
            settings = mesh.get_editor_property("nanite_settings")
            settings.set_editor_property("enabled", info["nanite"])
            if info["complex"]:                  # 复杂碰撞取自回退网格：保留全部三角形
                settings.set_editor_property("fallback_percent_triangles", 1.0)
                settings.set_editor_property("fallback_relative_error", 0.0)
            sub.set_nanite_settings(mesh, settings, True)
            if kinds.KINDS[info["kind"]].get("packed") and not info["nanite"] and info["triangles"] >= PACKED_LOD_MIN_TRIS:
                # 合并材质的非 Nanite 载具网格(火车车厢)：自动减面两级 LOD，同 import_rigs.py 的骨骼网格(见 packed.py)
                opts = unreal.StaticMeshReductionOptions()
                opts.set_editor_property("auto_compute_lod_screen_size", False)
                opts.set_editor_property("reduction_settings", [unreal.StaticMeshReductionSettings(percent_triangles=p, screen_size=z) for p, z in packed.LODS_WITH_BASE])
                sub.set_lods(mesh, opts)
            apply_collision(mesh, info)
            for k in info.get("sockets", []):
                socket = unreal.StaticMeshSocket(mesh)
                socket.set_editor_property("socket_name", k["name"])
                socket.set_editor_property("relative_location", unreal.Vector(k["pos"][0] * 100, k["pos"][1] * 100, k["pos"][2] * 100))
                socket.set_editor_property("relative_rotation", to_ue_rot(k["rot"]))
                mesh.add_socket(socket)
            eal.save_loaded_asset(mesh, False)
            check(name, mesh, bad)
        eal.delete_directory(TEMP)
        unreal.SystemLibrary.collect_garbage()
    log("meshes %d" % len(names))
    if bad:
        raise RuntimeError("problems: " + "; ".join(bad))


def check(name, mesh, bad):
    b = mesh.get_bounding_box()
    r = catalog[name]
    got = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]
    want = [v * 100 for v in r["min"] + r["max"]]
    if max(abs(x - y) for x, y in zip(got, want)) > 0.6:
        bad.append("%s bounds %s want %s" % (name, [round(v, 1) for v in got], [round(v, 1) for v in want]))
    if bool(mesh.get_editor_property("nanite_settings").get_editor_property("enabled")) != r["nanite"]:
        bad.append(name + " nanite flag")
    log("%s slots=%d tris=%d hits=%d bounds=%s" % (name, len(mesh.static_materials), r["triangles"], len(r["collision"]), [round(v, 1) for v in got]))


def main():
    for d in ("/Game/Asset/Core", "/Game/Asset/Basic"):
        eal.make_directory(d)
    parts = os.environ.get("PROPS_PART", "masters,textures,materials,meshes").split(",")
    for part, fn in (("masters", do_masters), ("textures", do_textures), ("materials", do_materials), ("meshes", do_meshes)):
        if part in parts:
            fn()
    log("done ok")


try:
    main()
except Exception:
    log("FAILED\n" + traceback.format_exc())
