# 把建筑材质导入主工程(步骤见README.md)：
#   /Game/Asset/{Core|Basic}/Building/Texture/T_B_<套名>_{D,N,ORM}   1K贴图
#   /Game/Asset/Core/Building/Material/M_Building            母材质：按建筑朝向和楼体角点铺贴图(每实例自定义数据，见FShellFrame)
#   /Game/Asset/{Core|Basic}/Building/Material/<材质名>      材质实例，参数来自 materials.py
#   /Game/Asset/Core/Building/Mesh/Box                        六材质槽的单位立方体(槽位：西 东 北 南 上 下 = Core的SURFACE_SIDE)
# 运行(关掉打开着的编辑器；可重复运行，已存在则覆盖)：
#   set BUILDING_TEX=<surfaces.py的输出目录>(默认本目录下的 Texture)
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<绝对路径>/Tools/Internal/Building/import_building.py" -unattended -stdout -FullStdOutLogOutput -nosplash
# 可选环境变量： BUILDING_PART=textures,materials,mesh   BUILDING_ONLY=<贴图套名,...>(只导这些贴图)
# 日志前缀BUILDING，最后一行 "done ok" 才算成功。
import json
import os
import struct
import sys
import tempfile
import traceback

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import materials  # noqa: E402
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from content_paths import asset_path  # noqa: E402

TEMP = "/Game/Asset/Core/Building/_import"
SRC = os.environ.get("BUILDING_TEX", os.path.join(os.path.dirname(os.path.abspath(__file__)), "Texture"))
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def texture_path(name):
    return asset_path("Building/Texture/" + name)


def material_path(name):
    return asset_path("Building/Material/" + name)


def mesh_path(name):
    return asset_path("Building/Mesh/" + name)
info = json.load(open(os.path.join(SRC, "surfaces.json"), encoding="utf-8"))
MACRO_METERS = info["Macro"]["size"]


def log(text):
    unreal.log_warning("BUILDING " + str(text))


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


def do_textures():
    only = [x for x in os.environ.get("BUILDING_ONLY", "").split(",") if x]
    sets = sorted({m["tex"] for m in materials.M.values()} | {"Macro"})
    files = []
    for s in sets:
        if only and s not in only:
            continue
        for k in (("D",) if s == "Macro" else ("D", "N", "ORM")):
            files.append((os.path.join(SRC, "T_B_%s_%s.png" % (s, k)), "T_B_%s_%s" % (s, k)))
    by_dest = {}
    for filename, name in files:
        by_dest.setdefault(texture_path(name).rsplit("/", 1)[0], []).append((filename, name))
    for dest, group in by_dest.items():
        import_files(group, dest)
    for _, name in files:
        t = eal.load_asset(texture_path(name))
        if not t:
            raise RuntimeError("texture import failed " + name)
        kind = name.rsplit("_", 1)[1]
        t.set_editor_property("srgb", kind == "D" and name != "T_B_Macro_D")
        t.set_editor_property("compression_settings", {"D": unreal.TextureCompressionSettings.TC_DEFAULT, "N": unreal.TextureCompressionSettings.TC_NORMALMAP,
                                                        "ORM": unreal.TextureCompressionSettings.TC_MASKS}[kind])
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        eal.save_loaded_asset(t, False)
    log("textures %d" % len(files))


# 局部坐标系：先把世界位置/法线按建筑朝向转回楼体轴向。F=材质参数Frame(cos,sin)，给没有每实例数据的网格(园区铺地)用。
LOCAL = """
float c = C * F.x - S * F.y, s = S * F.x + C * F.y;
float2 n = float2(N.x * c + N.y * s, -N.x * s + N.y * c);
float3 a = abs(float3(n, N.z));
bool flat_ = a.z > max(a.x, a.y);
bool alongY = a.x > a.y;
"""
# 墙面：站在墙外看，U向右、V向下；水平面：U=楼体x，V=楼体y。
UV_CODE = LOCAL + """
float3 d = P - O;
float2 l = float2(d.x * c + d.y * s, -d.x * s + d.y * c);
if (flat_) return l * 0.01;
return float2(alongY ? (n.x > 0 ? -l.y : l.y) : (n.y > 0 ? l.x : -l.x), -d.z) * 0.01;
"""
NORMAL_CODE = LOCAL + """
float3 t = float3(T.xy * K, T.z);
float3 tu = flat_ ? float3(1, 0, 0) : (alongY ? float3(0, n.x > 0 ? -1 : 1, 0) : float3(n.y > 0 ? 1 : -1, 0, 0));
float3 tv = flat_ ? float3(0, 1, 0) : float3(0, 0, -1);
float3 m = t.x * tu + t.y * tv + t.z * float3(n, N.z);
return normalize(float3(m.x * c - m.y * s, m.x * s + m.y * c, m.z));
"""


def build_master():
    path = material_path("M_Building")
    master_dir = path.rsplit("/", 1)[0]
    if eal.does_asset_exist(path):
        m = eal.load_asset(path)
        mel.delete_all_material_expressions(m)
    else:
        m = tools.create_asset("M_Building", master_dir, unreal.Material, unreal.MaterialFactoryNew())
    E = unreal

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
    data = [node("PerInstanceCustomData", -2200, i * 90, data_index=i, const_default_value=1.0 if i == 0 else 0.0) for i in range(5)]
    origin = op("AppendVector", -1850, 260, op("AppendVector", -2000, 200, data[2], data[3]), data[4])
    frame = node("VectorParameter", -2200, 500, parameter_name="Frame", default_value=E.LinearColor(1, 0, 0, 0))
    normal_ws = node("VertexNormalWS", -2200, 640)
    position = node("WorldPosition", -2200, -120)
    common = {"N": (normal_ws, ""), "C": (data[0], ""), "S": (data[1], ""), "F": (frame, "")}
    meters = custom("BuildingUV", UV_CODE, "CMOT_FLOAT2", {"P": (position, ""), "O": (origin, ""), **common}, -1600, 0)   # 米
    uv = op("Divide", -1350, 0, meters, scalar("Size", 1.0, -1600, 160))

    def sample(pname, stype, default, coord, y):
        s = node("TextureSampleParameter2D", -1050, y, parameter_name=pname, texture=eal.load_asset(texture_path(default)), sampler_type=getattr(E.MaterialSamplerType, stype))
        link(coord, "", s, "UVs")
        return s
    d = sample("BaseColorTexture", "SAMPLERTYPE_COLOR", "T_B_Brick_D", uv, 0)
    n = sample("NormalTexture", "SAMPLERTYPE_NORMAL", "T_B_Brick_N", uv, 260)
    orm = sample("ORMTexture", "SAMPLERTYPE_MASKS", "T_B_Brick_ORM", uv, 520)
    macro = sample("MacroTexture", "SAMPLERTYPE_LINEAR_COLOR", "T_B_Macro_D", op("Divide", -1350, 800, meters, node("Constant", -1600, 860, r=MACRO_METERS)), 780)
    tint = node("VectorParameter", -1050, -200, parameter_name="Tint", default_value=E.LinearColor(1, 1, 1, 1))     # 已除以贴图均值
    joint = node("VectorParameter", -800, -320, parameter_name="JointTint", default_value=E.LinearColor(0.3, 0.3, 0.3, 1))
    body = op("Multiply", -760, -60, d, tint, "RGB", "")
    mixed = node("LinearInterpolate", -540, -60)
    link(body, "", mixed, "A")
    link(joint, "", mixed, "B")
    link(orm, "B", mixed, "Alpha")
    shade = node("LinearInterpolate", -540, 760, const_a=1.0)
    link(op("Multiply", -760, 800, macro, node("Constant", -900, 900, r=2.0), "R", ""), "", shade, "B")
    link(scalar("Macro", 0.5, -760, 940), "", shade, "Alpha")
    mel.connect_material_property(op("Multiply", -300, 0, mixed, shade), "", E.MaterialProperty.MP_BASE_COLOR)
    rough = node("Saturate", -300, 420)
    link(op("Add", -420, 420, op("Multiply", -560, 420, orm, scalar("RoughMul", 1.0, -760, 460), "G", ""), scalar("RoughAdd", 0.0, -560, 560)), "", rough, "")
    mel.connect_material_property(rough, "", E.MaterialProperty.MP_ROUGHNESS)
    inv = node("OneMinus", -700, 620)
    link(orm, "B", inv, "")
    mel.connect_material_property(op("Multiply", -420, 640, inv, scalar("Metal", 0.0, -700, 700)), "", E.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(orm, "R", E.MaterialProperty.MP_AMBIENT_OCCLUSION)
    m.set_editor_property("tangent_space_normal", False)
    bump = custom("BuildingNormal", NORMAL_CODE, "CMOT_FLOAT3", {"T": (n, "RGB"), "K": (scalar("NormalStrength", 1.0, -1050, 420), ""), **common}, -560, 240)
    mel.connect_material_property(bump, "", E.MaterialProperty.MP_NORMAL)
    # 命令行建的材质要显式勾用途，否则独立运行的游戏里退回引擎默认灰色
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("used_with_nanite", True)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


def do_materials():
    master = build_master()
    for name, v in materials.M.items():
        path = material_path(name)
        mi = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, path.rsplit("/", 1)[0], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, master)
        s = info[v["tex"]]
        for pname, k in (("BaseColorTexture", "D"), ("NormalTexture", "N"), ("ORMTexture", "ORM")):
            t = eal.load_asset(texture_path("T_B_%s_%s" % (v["tex"], k)))
            assert t, (name, v["tex"], k)
            mel.set_material_instance_texture_parameter_value(mi, pname, t)
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*[c / s["mean"] for c in lin(v["tint"])], 1))
        mel.set_material_instance_vector_parameter_value(mi, "JointTint", unreal.LinearColor(*lin(v["joint"]), 1))
        for pname, value in dict(Size=s["size"], Metal=v["metal"], RoughMul=v["rough"], RoughAdd=v["rough_add"], NormalStrength=v["normal"], Macro=v["macro"]).items():
            mel.set_material_instance_scalar_parameter_value(mi, pname, value)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi, False)
    log("materials %d" % len(materials.M))


# ------------------------------------------------------------------ 六槽方块
SIDES = ["West", "East", "North", "South", "Up", "Down"]          # UE里的 -X +X -Y +Y +Z -Z


def box_glb(path):
    """边长1米、中心在原点的立方体，每个面一种材质。glTF坐标 = UE的(x, z, y)(导入后y、z对调)。"""
    faces = [((-1, 0, 0), (0, 1, 0)), ((1, 0, 0), (0, 1, 0)), ((0, -1, 0), (1, 0, 0)), ((0, 1, 0), (1, 0, 0)), ((0, 0, 1), (1, 0, 0)), ((0, 0, -1), (1, 0, 0))]
    blob, views, accs, prims = b"", [], [], []

    def add(data, ctype, typ, count, target, lo=None, hi=None):
        nonlocal blob
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        acc = {"bufferView": len(views) - 1, "componentType": ctype, "count": count, "type": typ}
        if lo:
            acc["min"], acc["max"] = lo, hi
        accs.append(acc)
        blob += data + b"\0" * (-len(data) % 4)
        return len(accs) - 1
    for k, (n, u) in enumerate(faces):
        v = (n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0])
        ue = [[0.5 * (n[i] + a * u[i] + b * v[i]) for i in range(3)] for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        pos = [(p[0], p[2], p[1]) for p in ue]
        nrm = (n[0], n[2], n[1])
        e1, e2 = [pos[1][i] - pos[0][i] for i in range(3)], [pos[2][i] - pos[0][i] for i in range(3)]
        cross = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
        order = [0, 1, 2, 0, 2, 3] if sum(a * b for a, b in zip(cross, nrm)) > 0 else [0, 2, 1, 0, 3, 2]
        prims.append({"attributes": {"POSITION": add(struct.pack("<12f", *[c for p in pos for c in p]), 5126, "VEC3", 4, 34962, [min(p[i] for p in pos) for i in range(3)], [max(p[i] for p in pos) for i in range(3)]),
                                     "NORMAL": add(struct.pack("<12f", *(nrm * 4)), 5126, "VEC3", 4, 34962),
                                     "TEXCOORD_0": add(struct.pack("<8f", 0, 0, 1, 0, 1, 1, 0, 1), 5126, "VEC2", 4, 34962)},
                      "indices": add(struct.pack("<6H", *order), 5123, "SCALAR", 6, 34963), "material": k})
    doc = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "Box"}], "meshes": [{"name": "Box", "primitives": prims}],
           "materials": [{"name": s} for s in SIDES], "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accs}
    js = json.dumps(doc).encode()
    js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(blob)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(blob), 0x004E4942) + blob)


def do_mesh():
    folder = tempfile.mkdtemp()
    src = os.path.join(folder, "Box.glb")
    box_glb(src)
    if eal.does_directory_exist(TEMP):
        eal.delete_directory(TEMP)
    import_files([(src, "Box")], TEMP)
    found = [p for p in eal.list_assets(TEMP, recursive=True) if isinstance(eal.load_asset(p), unreal.StaticMesh)]
    assert len(found) == 1, found
    path = mesh_path("Box")
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    eal.rename_asset(found[0].split(".")[0], path)
    mesh = eal.load_asset(path)
    names = [str(s.material_slot_name) for s in mesh.static_materials]
    assert names == SIDES, names
    white = eal.load_asset(material_path("White"))
    for i in range(6):
        mesh.set_material(i, white)
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    settings = mesh.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", True)
    sub.set_nanite_settings(mesh, settings, True)
    sub.remove_collisions(mesh)
    sub.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    eal.save_loaded_asset(mesh, False)
    eal.delete_directory(TEMP)
    # 核对：每个槽位的面朝向和包围盒
    for slot, want in enumerate([(-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0), (0, 0, 1), (0, 0, -1)]):
        verts, _, normals, _, _ = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, slot)
        assert all(n.to_tuple() == want for n in normals), (SIDES[slot], [n.to_tuple() for n in normals])
        assert all(abs(sum(a * b for a, b in zip(v.to_tuple(), want)) - 50) < 0.01 for v in verts), SIDES[slot]
    log("box ok")


def main():
    parts = os.environ.get("BUILDING_PART", "textures,materials,mesh").split(",")
    if "textures" in parts:
        do_textures()
    if "materials" in parts:
        do_materials()
    if "mesh" in parts:
        do_mesh()
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
