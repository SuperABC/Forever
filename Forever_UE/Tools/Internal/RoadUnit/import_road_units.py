# 把 make_road_units.py 生成的道路单元导入主工程：
#   /Game/Asset/Core/Roadnet/Unit/Material/M_RoadUnit       主材质：贴图沿道路方向铺(公式同建筑的 M_Building，Tools/Internal/Building/import_building.py)，
#                                                      顶点偏移按每实例数据把路面在弯道上扭成曲面(同旧的 PureColorRoadnet)
#   /Game/Asset/Core/Roadnet/Unit/Material/MI_Road_<槽名>   材质实例，贴图借建筑的 /Game/Asset/{Core|Basic}/Building/Texture/T_B_*
#   /Game/Asset/Core/Roadnet/Unit/Mesh/default_<6位>[_t|_b]  一律开 Nanite，复杂碰撞当简单碰撞
# 每实例数据(ForeverRoadnetFrameworkComponent::BuildRoadInstances)：0/1=沿路方向(cos,sin)，2=扭转系数，3/4=本节中心世界XY(cm)，5=偏航曲率(1/cm)。
# 没有每实例数据的网格(路口、开口的程序网格)取默认值(1,0,0,0,0,0)，退化成世界坐标铺贴、不偏移。
# 运行(关掉编辑器；可重复运行)：
#   set ROAD_UNIT_DIR=<make_road_units.py的输出目录>    set BUILDING_TEX=<Tools/Internal/Building/surfaces.py 的输出目录(读 surfaces.json)>
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<绝对路径>/Tools/Internal/RoadUnit/import_road_units.py" -unattended -stdout -FullStdOutLogOutput -nosplash
# 可选：ROAD_UNIT_PART=materials,meshes；ROAD_UNIT_ONLY=<名字前缀,...>。日志前缀 ROADUNIT，最后一行 "done ok" 才算成功。
import json
import os
import traceback

import unreal

ROOT = "/Game/Asset/Core/Roadnet/Unit"
MESH_DIR, MATERIAL_DIR, TEMP = ROOT + "/Mesh", ROOT + "/Material", ROOT + "/_import"
def load_btex(name):
    """Building textures are split between Core and Basic; look in both."""
    for side in ("Core", "Basic"):
        path = "/Game/Asset/%s/Building/Texture/%s" % (side, name)
        if eal.does_asset_exist(path):
            return eal.load_asset(path)
    return None
SRC = os.environ.get("ROAD_UNIT_DIR", ".")
catalog = json.load(open(os.path.join(SRC, "road_units.json"), encoding="utf-8"))
info = json.load(open(os.path.join(os.environ.get("BUILDING_TEX", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Building", "Texture")), "surfaces.json"), encoding="utf-8"))
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
E = unreal

# 槽名 -> (建筑贴图套, 颜色, 接缝颜色, 金属度, 粗糙度倍数, 粗糙度加, 法线强度, 大尺度明暗)
MATS = {
    "Asphalt": ("Asphalt", "4f5052", "4f5052", 0.0, 1.0, 0.0, 1.0, 0.5),
    "LineWhite": ("Render", "e4e4e0", "e4e4e0", 0.0, 0.8, 0.0, 0.5, 0.15),
    "LineYellow": ("Render", "d6a21e", "d6a21e", 0.0, 0.8, 0.0, 0.5, 0.15),
    "Curb": ("FairConcrete", "aeaca6", "6a6864", 0.0, 1.0, 0.0, 1.0, 0.3),
    "Grass": ("Grass", "8b9176", "8b9176", 0.0, 1.0, 0.0, 1.0, 0.4),
    "Paving": ("Paver", "7e7b75", "5d5a55", 0.0, 1.0, 0.0, 1.0, 0.35),
    "TunnelTile": ("WallTile", "e2e2de", "b4b2ac", 0.0, 1.0, 0.0, 1.0, 0.0),
    "TunnelConcrete": ("FairConcrete", "9d9b95", "62605c", 0.0, 1.0, 0.0, 1.0, 0.35),
    "Deck": ("FairConcrete", "8f8d88", "5e5c58", 0.0, 1.0, 0.0, 1.0, 0.4),
    "Rail": ("SteelPanel", "c2c6c8", "c2c6c8", 0.7, 0.7, 0.0, 0.5, 0.0),
    "TunnelLight": ("Render", "fff3dc", "fff3dc", 0.0, 0.5, 0.0, 0.0, 0.0),
}
# 自发光(乘在底色上，单位同家具的 EMISSIVE_NITS 约定)：隧道顶棚灯常亮
EMISSIVE = {"TunnelLight": 400.0}
# 水平面按世界坐标铺贴图(不按每节路的方向)：路口、开口、Core 加的小路是程序网格，没有每实例数据，本来就按世界坐标铺；
# 沥青也这么铺，大路和它们接缝处的纹理才连得上(2026-12-18)。车道线、路缘石等有方向感的仍沿路铺。
WORLD_FLAT = {"Asphalt"}

# 和建筑主材质同一套局部坐标(Tools/Internal/Building/import_building.py 的 LOCAL/UV_CODE/NORMAL_CODE)：
# 世界位置和法线按道路方向(C,S)转到沿路坐标，水平面 U=沿路、V=横向，竖面 U=水平、V=向下，单位米。
LOCAL = """
float c = C * F.x - S * F.y, s = S * F.x + C * F.y;
float2 n = float2(N.x * c + N.y * s, -N.x * s + N.y * c);
float3 a = abs(float3(n, N.z));
bool flat_ = a.z > max(a.x, a.y);
bool alongY = a.x > a.y;
"""
UV_CODE = LOCAL + """
float3 d = P - O;
float2 l = float2(d.x * c + d.y * s, -d.x * s + d.y * c);
if (flat_) return W > 0.5 ? P.xy * 0.01 : l * 0.01;   // WorldFlat：水平面按世界坐标铺(和路口、开口、小路的程序网格一致，接缝处连续)
return float2(alongY ? (n.x > 0 ? -l.y : l.y) : (n.y > 0 ? l.x : -l.x), -d.z) * 0.01;
"""
NORMAL_CODE = LOCAL + """
float3 t = float3(T.xy * K, T.z);
if (flat_ && W > 0.5) return normalize(float3(t.x, t.y, 0) + t.z * N);
float3 tu = flat_ ? float3(1, 0, 0) : (alongY ? float3(0, n.x > 0 ? -1 : 1, 0) : float3(n.y > 0 ? 1 : -1, 0, 0));
float3 tv = flat_ ? float3(0, 1, 0) : float3(0, 0, -1);
float3 m = t.x * tu + t.y * tv + t.z * float3(n, N.z);
return normalize(float3(m.x * c - m.y * s, m.x * s + m.y * c, m.z));
"""
# 弯道扭曲(同旧 PureColorRoadnet)：z += 沿路 × 横向 × 扭转 / max(1 - 曲率 × 横向, 0.5)。扭转=坡度×曲率(BuildRoadInstances)，不能再除以2，否则弯坡路相邻两节接不上
WPO_CODE = """
float2 d = P.xy - O.xy;
float along = dot(d, float2(C, S));
float side = dot(d, float2(-S, C));
return float3(0, 0, along * side * T / max(1 - K * side, 0.5));
"""


def log(text):
    unreal.log_warning("ROADUNIT " + str(text))


def lin(h):
    c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return [v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c]


def build_master():
    path = MATERIAL_DIR + "/M_RoadUnit"
    if eal.does_asset_exist(path):
        m = eal.load_asset(path)
        mel.delete_all_material_expressions(m)
    else:
        m = tools.create_asset("M_RoadUnit", MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y, **props):
        n = mel.create_material_expression(m, getattr(E, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(a, out, b, inp):
        assert mel.connect_material_expressions(a, out, b, inp), (a.get_class().get_name(), out, b.get_class().get_name(), inp)

    def scalar(pname, default, x, y):
        return node("ScalarParameter", x, y, parameter_name=pname, default_value=default)

    def op(cls, x, y, a, b, ao="", bo=""):
        n = node(cls, x, y)
        link(a, ao, n, "A")
        link(b, bo, n, "B")
        return n

    def custom(desc, code, kind, inputs, x, y):
        n = node("Custom", x, y, description=desc, code=code, output_type=getattr(E.CustomMaterialOutputType, kind))
        pins = []
        for pname in inputs:
            pin = E.CustomInput()
            pin.set_editor_property("input_name", pname)
            pins.append(pin)
        n.set_editor_property("inputs", pins)
        for pname, (src, out) in inputs.items():
            link(src, out, n, pname)
        return n
    data = [node("PerInstanceCustomData", -2200, i * 90, data_index=i, const_default_value=1.0 if i == 0 else 0.0) for i in range(6)]
    origin = op("AppendVector", -1850, 260, op("AppendVector", -2000, 200, data[3], data[4]), node("Constant", -2000, 320, r=0.0))
    frame = node("VectorParameter", -2200, 600, parameter_name="Frame", default_value=E.LinearColor(1, 0, 0, 0))
    normal_ws = node("VertexNormalWS", -2200, 740)
    position = node("WorldPosition", -2200, -120)
    world_flat = node("ScalarParameter", -2200, 860, parameter_name="WorldFlat", default_value=0.0)
    common = {"N": (normal_ws, ""), "C": (data[0], ""), "S": (data[1], ""), "F": (frame, ""), "W": (world_flat, "")}
    meters = custom("RoadUV", UV_CODE, "CMOT_FLOAT2", {"P": (position, ""), "O": (origin, ""), **common}, -1600, 0)
    uv = op("Divide", -1350, 0, meters, scalar("Size", 1.0, -1600, 160))

    def sample(pname, stype, default, coord, y):
        s = node("TextureSampleParameter2D", -1050, y, parameter_name=pname, texture=load_btex(default), sampler_type=getattr(E.MaterialSamplerType, stype))
        link(coord, "", s, "UVs")
        return s
    d = sample("BaseColorTexture", "SAMPLERTYPE_COLOR", "T_B_Asphalt_D", uv, 0)
    n = sample("NormalTexture", "SAMPLERTYPE_NORMAL", "T_B_Asphalt_N", uv, 260)
    orm = sample("ORMTexture", "SAMPLERTYPE_MASKS", "T_B_Asphalt_ORM", uv, 520)
    macro = sample("MacroTexture", "SAMPLERTYPE_LINEAR_COLOR", "T_B_Macro_D", op("Divide", -1350, 800, meters, node("Constant", -1600, 860, r=info["Macro"]["size"])), 780)
    tint = node("VectorParameter", -1050, -200, parameter_name="Tint", default_value=E.LinearColor(1, 1, 1, 1))
    joint = node("VectorParameter", -800, -320, parameter_name="JointTint", default_value=E.LinearColor(0.3, 0.3, 0.3, 1))
    body = op("Multiply", -760, -60, d, tint, "RGB", "")
    mixed = node("LinearInterpolate", -540, -60)
    link(body, "", mixed, "A")
    link(joint, "", mixed, "B")
    link(orm, "B", mixed, "Alpha")
    shade = node("LinearInterpolate", -540, 760, const_a=1.0)
    link(op("Multiply", -760, 800, macro, node("Constant", -900, 900, r=2.0), "R", ""), "", shade, "B")
    link(scalar("Macro", 0.5, -760, 940), "", shade, "Alpha")
    color = op("Multiply", -300, 0, mixed, shade)
    mel.connect_material_property(color, "", E.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(op("Multiply", -150, 120, color, scalar("Emissive", 0.0, -300, 160)), "", E.MaterialProperty.MP_EMISSIVE_COLOR)
    rough = node("Saturate", -300, 420)
    link(op("Add", -420, 420, op("Multiply", -560, 420, orm, scalar("RoughMul", 1.0, -760, 460), "G", ""), scalar("RoughAdd", 0.0, -560, 560)), "", rough, "")
    mel.connect_material_property(rough, "", E.MaterialProperty.MP_ROUGHNESS)
    inv = node("OneMinus", -700, 620)
    link(orm, "B", inv, "")
    mel.connect_material_property(op("Multiply", -420, 640, inv, scalar("Metal", 0.0, -700, 700)), "", E.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(orm, "R", E.MaterialProperty.MP_AMBIENT_OCCLUSION)
    m.set_editor_property("tangent_space_normal", False)
    bump = custom("RoadNormal", NORMAL_CODE, "CMOT_FLOAT3", {"T": (n, "RGB"), "K": (scalar("NormalStrength", 1.0, -1050, 420), ""), **common}, -560, 240)
    mel.connect_material_property(bump, "", E.MaterialProperty.MP_NORMAL)
    wpo_pos = node("WorldPosition", -2200, 1000, world_position_shader_offset=E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    wpo = custom("RoadTwist", WPO_CODE, "CMOT_FLOAT3", {"P": (wpo_pos, ""), "O": (origin, ""), "C": (data[0], ""), "S": (data[1], ""), "T": (data[2], ""), "K": (data[5], "")}, -560, 1000)
    mel.connect_material_property(wpo, "", E.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("used_with_nanite", True)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


def do_materials():
    master = build_master()
    for name, (tex, tint, joint, metal, rough, rough_add, normal, macro) in MATS.items():
        path = "%s/MI_Road_%s" % (MATERIAL_DIR, name)
        mi = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset("MI_Road_" + name, MATERIAL_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, master)
        mel.clear_all_material_instance_parameters(mi)
        s = info[tex]
        for pname, k in (("BaseColorTexture", "D"), ("NormalTexture", "N"), ("ORMTexture", "ORM")):
            t = load_btex("T_B_%s_%s" % (tex, k))
            assert t, (name, tex, k)
            mel.set_material_instance_texture_parameter_value(mi, pname, t)
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*[c / s["mean"] for c in lin(tint)], 1))
        mel.set_material_instance_vector_parameter_value(mi, "JointTint", unreal.LinearColor(*lin(joint), 1))
        for pname, value in dict(Size=s["size"], Metal=metal, RoughMul=rough, RoughAdd=rough_add, NormalStrength=normal, Macro=macro, Emissive=EMISSIVE.get(name, 0.0), WorldFlat=1.0 if name in WORLD_FLAT else 0.0).items():
            mel.set_material_instance_scalar_parameter_value(mi, pname, value)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi, False)
    log("materials %d" % len(MATS))


def import_files(files, dest):
    tasks = []
    for filename, name in files:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=filename, destination_path=dest, destination_name=name, replace_existing=True, automated=True, save=False).items():
            t.set_editor_property(k, v)
        tasks.append(t)
    tools.import_asset_tasks(tasks)


def do_meshes():
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    only = [x for x in os.environ.get("ROAD_UNIT_ONLY", "").split(",") if x]
    suffix = os.environ.get("ROAD_UNIT_SUFFIX", "")             # 只导某一版：_t / _b
    names = [n for n in sorted(catalog) if (not only or any(n.startswith(o) for o in only)) and (not suffix or n.endswith(suffix))]
    mis = {k: eal.load_asset("%s/MI_Road_%s" % (MATERIAL_DIR, k)) for k in MATS}
    bad = []
    for start in range(0, len(names), 40):
        batch = names[start:start + 40]
        if eal.does_directory_exist(TEMP):
            eal.delete_directory(TEMP)
        import_files([(os.path.join(SRC, n + ".glb"), n) for n in batch], TEMP)
        for name in batch:
            path, temp = "%s/%s" % (MESH_DIR, name), "{0}/{1}/StaticMeshes/{1}".format(TEMP, name)
            if not eal.does_asset_exist(temp):
                bad.append(name + " (import)")
                continue
            if eal.does_asset_exist(path):
                eal.delete_asset(path)
            eal.rename_asset(temp, path)
            mesh = eal.load_asset(path)
            for i, slot in enumerate(mesh.static_materials):
                want = str(slot.material_slot_name)
                if want not in mis:
                    bad.append("%s slot %s" % (name, want))
                else:
                    mesh.set_material(i, mis[want])
            settings = mesh.get_editor_property("nanite_settings")
            settings.set_editor_property("enabled", True)
            settings.set_editor_property("fallback_percent_triangles", 1.0)   # 复杂碰撞取自回退网格：保留全部三角形
            settings.set_editor_property("fallback_relative_error", 0.0)
            sub.set_nanite_settings(mesh, settings, True)
            body = mesh.get_editor_property("body_setup")
            mesh.modify()
            body.modify()
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            eal.save_loaded_asset(mesh, False)
            b = mesh.get_bounding_box()
            r = catalog[name]
            got = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]
            want = [v * 100 for v in r["min"] + r["max"]]
            if max(abs(x - y) for x, y in zip(got, want)) > 0.6:
                bad.append("%s bounds %s want %s" % (name, [round(v, 1) for v in got], [round(v, 1) for v in want]))
        eal.delete_directory(TEMP)
        unreal.SystemLibrary.collect_garbage()
        log("meshes %d/%d" % (min(start + 40, len(names)), len(names)))
    if bad:
        raise RuntimeError("problems: " + "; ".join(bad[:20]))


def main():
    for d in (MESH_DIR, MATERIAL_DIR):
        eal.make_directory(d)
    parts = os.environ.get("ROAD_UNIT_PART", "materials,meshes").split(",")
    if "materials" in parts:
        do_materials()
    if "meshes" in parts:
        do_meshes()
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
