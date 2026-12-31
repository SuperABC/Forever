# 把 make_furniture.py 生成的家具导入主工程(步骤见README.md)：
#   /Game/Asset/{Core|Basic}/Room/Texture/T_<套名>_{D,N,ORM}     共用贴图(1K)
#   /Game/Asset/Core/Room/Material/M_Furniture           不透明主材质；M_FurnitureGlass 玻璃(抖动镂空，Nanite不支持半透明)；M_RoomLamp 房间灯的灯罩
#   /Game/Asset/Basic/Room/Material/MI_<材质名>            材质实例，参数来自 materials.py(只建furniture.json里用到的)
#   /Game/Asset/Basic/Room/Mesh/<名字>                     StaticMesh：一律开Nanite；简单碰撞=furniture.json的collision(盒/胶囊)
# 运行(关掉打开着的编辑器；可重复运行，已存在则覆盖)：
#   set FURNITURE_DIR=<make_furniture.py的输出目录>   贴图目录用 FURN_TEX(默认 <FURNITURE_DIR>/../Texture)
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<绝对路径>/Tools/Internal/Furniture/import_furniture.py" -unattended -stdout -FullStdOutLogOutput -nosplash
# 可选环境变量：
#   FURNITURE_PART=textures,materials,meshes         只做其中几步(默认全做)
#   FURNITURE_ONLY=<名字或前缀,...>                   只导这些网格
#   FURNITURE_COLLISION_ONLY=1                       只把碰撞体写进已有网格，不重新导入
# 注意：命令行里print不显示，日志用unreal.log_warning(前缀FURNITURE)，最后一行 "done ok" 才算成功。
import json
import os
import sys
import traceback

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import materials  # noqa: E402
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from content_paths import asset_path  # noqa: E402

TEMP = "/Game/Asset/Basic/Room/_import"
SRC = os.environ.get("FURNITURE_DIR", ".")
TEX_SRC = os.environ.get("FURN_TEX", os.path.join(SRC, "..", "Texture"))
EMISSIVE_NITS = 150.0     # materials.py里emissive=1对应的亮度(尼特)
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def texture_path(name):
    return asset_path("Room/Texture/" + name)


def material_path(name):
    return asset_path("Room/Material/" + name)


def mesh_path(name):
    return asset_path("Room/Mesh/" + name)
catalog = json.load(open(os.path.join(SRC, "furniture.json"), encoding="utf-8"))
tex_info = json.load(open(os.path.join(TEX_SRC, "textures.json"), encoding="utf-8"))


def log(text):
    unreal.log_warning("FURNITURE " + str(text))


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


# -------------------------------------------------------------------- 贴图
def used_sets():
    names = {m for r in catalog.values() for m in r["materials"]}
    return names, {materials.M[m]["tex"] for m in names}


def do_textures():
    _, sets = used_sets()
    files = []
    for s in sorted(sets):
        for k in ("D", "N", "ORM"):
            f = os.path.join(TEX_SRC, "T_%s_%s.png" % (s, k))
            if os.path.exists(f):
                files.append((f, "T_%s_%s" % (s, k)))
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
        t.set_editor_property("srgb", kind == "D")
        t.set_editor_property("compression_settings", {"D": unreal.TextureCompressionSettings.TC_BC7 if name[2:-2] in ("Goods", "Books", "Posters", "Screens", "Signs") else unreal.TextureCompressionSettings.TC_DEFAULT,
                                                        "N": unreal.TextureCompressionSettings.TC_NORMALMAP, "ORM": unreal.TextureCompressionSettings.TC_MASKS}[kind])
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        eal.save_loaded_asset(t, False)
    log("textures %d" % len(files))


# -------------------------------------------------------------------- 材质
def build_master(name, glass):
    path = material_path(name)
    if eal.does_asset_exist(path):
        m = eal.load_asset(path)
        mel.delete_all_material_expressions(m)
    else:
        m = tools.create_asset(name, path.rsplit("/", 1)[0], unreal.Material, unreal.MaterialFactoryNew())
    E = unreal

    def node(cls, x, y, **props):
        n = mel.create_material_expression(m, getattr(E, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(a, out, b, inp):
        assert mel.connect_material_expressions(a, out, b, inp), (name, a.get_class().get_name(), out, b.get_class().get_name(), inp)

    def scalar(pname, default, x, y):
        return node("ScalarParameter", x, y, parameter_name=pname, default_value=default)

    def op(cls, x, y, a, b, ao="", bo=""):
        n = node(cls, x, y)
        link(a, ao, n, "A")
        link(b, bo, n, "B")
        return n
    uv = node("TextureCoordinate", -1500, 0)
    coord = op("Multiply", -1300, 0, uv, scalar("UVScale", 1.0, -1500, 120))
    base = [None] * 3
    for i, (pname, stype, default) in enumerate((("BaseColorTexture", "SAMPLERTYPE_COLOR", "T_Oak_D"), ("NormalTexture", "SAMPLERTYPE_NORMAL", "T_Oak_N"), ("ORMTexture", "SAMPLERTYPE_MASKS", "T_Oak_ORM"))):
        s = node("TextureSampleParameter2D", -1050, i * 260, parameter_name=pname, texture=eal.load_asset(texture_path(default)), sampler_type=getattr(E.MaterialSamplerType, stype))
        link(coord, "", s, "UVs")
        base[i] = s
    d, n, orm = base
    vc = node("VertexColor", -1050, 820)                       # R=遮蔽 G=凸棱
    tint = node("VectorParameter", -1050, -200, parameter_name="Tint", default_value=E.LinearColor(1, 1, 1, 1))
    color = op("Multiply", -780, -60, d, tint, "RGB", "")
    # 棱边磨损：凸棱处往浅色混，强度Wear
    wear = node("Saturate", -560, 180)
    link(op("Multiply", -700, 180, vc, scalar("Wear", 0.0, -900, 1000), "G"), "", wear, "")
    worn = node("LinearInterpolate", -400, -60)
    light = node("LinearInterpolate", -580, 20, const_b=0.55, const_alpha=0.45)
    link(color, "", light, "A")
    link(color, "", worn, "A")
    link(light, "", worn, "B")
    link(wear, "", worn, "Alpha")
    # 缝隙里压暗一点(遮蔽另外还进AO)
    dark = node("LinearInterpolate", -580, 320, const_a=1.0)
    link(vc, "R", dark, "B")
    link(scalar("AOTint", 0.45, -800, 420), "", dark, "Alpha")
    final = op("Multiply", -220, 0, worn, dark)
    mel.connect_material_property(final, "", E.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(orm, "B", E.MaterialProperty.MP_METALLIC)
    rough = op("Add", -380, 520, op("Multiply", -560, 520, orm, scalar("RoughMul", 1.0, -800, 560), "G"), scalar("RoughAdd", 0.0, -560, 660))
    sat = node("Saturate", -220, 520)
    link(rough, "", sat, "")
    mel.connect_material_property(sat, "", E.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(op("Multiply", -380, 760, orm, vc, "R", "R"), "", E.MaterialProperty.MP_AMBIENT_OCCLUSION)
    flat = node("LinearInterpolate", -380, 900)                 # 法线强度
    link(node("Constant3Vector", -620, 900, constant=E.LinearColor(0, 0, 1, 1)), "", flat, "A")
    link(n, "RGB", flat, "B")
    link(scalar("NormalStrength", 1.0, -620, 1040), "", flat, "Alpha")
    mel.connect_material_property(flat, "", E.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(op("Multiply", -220, 1180, color, scalar("Emissive", 0.0, -420, 1260)), "", E.MaterialProperty.MP_EMISSIVE_COLOR)
    if glass:
        m.set_editor_property("blend_mode", E.BlendMode.BLEND_MASKED)
        m.set_editor_property("dither_opacity_mask", False)
        # 引擎自带的DitherTemporalAA在Nanite里不随帧变化，时间抗锯齿抹不平，会留下固定的白点；自己按帧偏移噪声。
        dither = node("Custom", -220, 1400)
        dither.set_editor_property("output_type", E.CustomMaterialOutputType.CMOT_FLOAT1)
        dither.set_editor_property("description", "FrameDither")
        pin = E.CustomInput()
        pin.set_editor_property("input_name", "Alpha")
        dither.set_editor_property("inputs", [pin])
        dither.set_editor_property("code", "float2 p = floor(Parameters.SvPosition.xy) + 5.588238 * float(View.StateFrameIndex % 64);\n"
                                           "float n = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));\nreturn n < Alpha ? 1.0 : 0.0;")
        link(scalar("Opacity", 0.3, -420, 1400), "", dither, "Alpha")
        mel.connect_material_property(dither, "", E.MaterialProperty.MP_OPACITY_MASK)
        m.set_editor_property("opacity_mask_clip_value", 0.5)
    # 命令行建的材质这些使用标志默认False，独立运行的游戏里不会自动补，会退回引擎默认灰材质：必须显式勾上。
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("used_with_nanite", True)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


def build_lamp_master():
    """房间灯的灯罩：发光 = Color × EmissiveStrength(尼特) × 逐实例数据0(房间亮度0~1)。没写过逐实例数据时按1(蓝图编辑器里看得到亮的样子)。"""
    path = material_path("M_RoomLamp")
    m = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset("M_RoomLamp", path.rsplit("/", 1)[0], unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)

    def node(cls, x, y, **props):
        n = mel.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n
    color = node("VectorParameter", -800, 0, parameter_name="Color", default_value=unreal.LinearColor(1, 0.9, 0.75, 1))
    base = node("Multiply", -300, 0, const_b=0.75)
    mel.connect_material_expressions(color, "", base, "A")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(node("Constant", -300, 150, r=0.45), "", unreal.MaterialProperty.MP_ROUGHNESS)
    strength = node("ScalarParameter", -800, 300, parameter_name="EmissiveStrength", default_value=700.0)
    level = node("PerInstanceCustomData", -800, 420, data_index=0, const_default_value=1.0)
    a = node("Multiply", -550, 330)
    mel.connect_material_expressions(strength, "", a, "A")
    mel.connect_material_expressions(level, "", a, "B")
    b = node("Multiply", -300, 300)
    mel.connect_material_expressions(color, "", b, "A")
    mel.connect_material_expressions(a, "", b, "B")
    mel.connect_material_property(b, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("used_with_nanite", True)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


def do_materials():
    names, _ = used_sets()
    # 只导几件时(FURNITURE_ONLY)家具主材质已经在，不重建
    only = os.environ.get("FURNITURE_ONLY", "") and eal.does_asset_exist(material_path("M_Furniture"))
    masters = {glass: eal.load_asset(material_path(n)) if only else build_master(n, glass) for glass, n in ((False, "M_Furniture"), (True, "M_FurnitureGlass"))}
    lamp_master = build_lamp_master() if any(materials.M[n].get("lamp") for n in names) else None
    white = None
    for name in sorted(names):
        s = materials.M[name]
        atlas, tex = s.get("atlas", False), s["tex"]
        glass = s.get("glass") is not None
        path = material_path("MI_" + name)
        mi = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset("MI_" + name, path.rsplit("/", 1)[0], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if s.get("lamp"):
            mel.set_material_instance_parent(mi, lamp_master)
            mel.clear_all_material_instance_parameters(mi)
            c = lin(s["tint"])
            mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(c[0], c[1], c[2], 1))
            mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", s["lamp"])
            mel.update_material_instance(mi)
            eal.save_loaded_asset(mi, False)
            continue
        mel.set_material_instance_parent(mi, masters[glass])
        mel.clear_all_material_instance_parameters(mi)
        info = tex_info.get(tex, {"size": 1.0, "mean": 1.0})
        tint = [v / info["mean"] for v in lin(s["tint"])]
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        mel.set_material_instance_texture_parameter_value(mi, "BaseColorTexture", eal.load_asset(texture_path("T_%s_D" % tex)))
        # 图集没有自己的法线/ORM：借光面塑料那套，粗糙度直接给
        other = "Gloss" if atlas else tex
        mel.set_material_instance_texture_parameter_value(mi, "NormalTexture", eal.load_asset(texture_path("T_%s_N" % other)))
        mel.set_material_instance_texture_parameter_value(mi, "ORMTexture", eal.load_asset(texture_path("T_%s_ORM" % other)))
        values = {"UVScale": 1.0 if atlas else 1.0 / info["size"], "RoughMul": 0.0 if atlas else s.get("rough", 1.0), "RoughAdd": s.get("rough", 0.5) if atlas else s.get("rough_add", 0.0),
                  "NormalStrength": 0.0 if atlas else s.get("normal", 1.0), "Wear": s.get("wear", 0.0), "Emissive": s.get("emissive", 0.0) * EMISSIVE_NITS}
        if glass:
            values["Opacity"] = s["glass"]
        for k, v in values.items():
            mel.set_material_instance_scalar_parameter_value(mi, k, v)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi, False)
    log("materials %d" % len(names))


# -------------------------------------------------------------------- 网格
def to_ue_rot(rot):
    """家具局部系(右手，度，先X后Y后Z)的旋转 -> UE的Rotator：Y轴取反后的基向量重新算。"""
    import math
    rx, ry, rz = (math.radians(v) for v in rot)
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    ex = (cz * cy, sz * cy, -sy)                                              # 局部X轴
    ez = (cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx)            # 局部Z轴
    return unreal.MathLibrary.make_rot_from_xz(unreal.Vector(ex[0], -ex[1], ex[2]), unreal.Vector(ez[0], -ez[1], ez[2]))


def apply_collision(mesh, info):
    """collision(米，家具局部系：+X正面、+Y右手边) -> 资产简单碰撞。复杂碰撞一律用简单碰撞代替。"""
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
    body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)


def chosen():
    only = [x for x in os.environ.get("FURNITURE_ONLY", "").split(",") if x]
    return [n for n in sorted(catalog) if not only or any(n == o or n.startswith(o) for o in only)]


def do_meshes():
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    names = chosen()
    bad = []
    for start in range(0, len(names), 20):                     # 分批，免得一次占太多内存
        batch = names[start:start + 20]
        if eal.does_directory_exist(TEMP):
            eal.delete_directory(TEMP)
        import_files([(os.path.join(SRC, n + ".glb"), n) for n in batch], TEMP)
        for name in batch:
            path, temp = mesh_path(name), "{0}/{1}/StaticMeshes/{1}".format(TEMP, name)
            if not eal.does_asset_exist(temp):
                bad.append(name + " (import)")
                continue
            if eal.does_asset_exist(path):
                eal.delete_asset(path)
            eal.rename_asset(temp, path)
            mesh = eal.load_asset(path)
            slots = mesh.static_materials
            for i, slot in enumerate(slots):
                want = str(slot.material_slot_name)
                mi = eal.load_asset(material_path("MI_" + want))
                if not mi:
                    bad.append("%s slot %s" % (name, want))
                else:
                    mesh.set_material(i, mi)
            settings = mesh.get_editor_property("nanite_settings")
            settings.set_editor_property("enabled", True)
            sub.set_nanite_settings(mesh, settings, True)
            apply_collision(mesh, catalog[name])
            eal.save_loaded_asset(mesh, False)
            check(name, mesh, bad)
        eal.delete_directory(TEMP)
        unreal.SystemLibrary.collect_garbage()
    log("meshes %d" % len(names))
    if bad:
        raise RuntimeError("problems: " + "; ".join(bad))


def check(name, mesh, bad):
    """导入后核对：包围盒和源数据一致(轴向、单位)、Nanite开着。"""
    b = mesh.get_bounding_box()
    r = catalog[name]
    got = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]
    want = [v * 100 for v in r["min"] + r["max"]]
    if max(abs(x - y) for x, y in zip(got, want)) > 0.6:
        bad.append("%s bounds %s want %s" % (name, [round(v, 1) for v in got], [round(v, 1) for v in want]))
    if not mesh.get_editor_property("nanite_settings").get_editor_property("enabled"):
        bad.append(name + " nanite off")
    log("%s slots=%d tris=%d hits=%d" % (name, len(mesh.static_materials), r["triangles"], len(r["collision"])))


def main():
    for side in ("Core", "Basic"):
        for sub in ("Mesh", "Material", "Texture"):
            eal.make_directory("/Game/Asset/%s/Room/%s" % (side, sub))
    if os.environ.get("FURNITURE_COLLISION_ONLY", "") not in ("", "0"):
        for name in chosen():
            mesh = eal.load_asset(mesh_path(name))
            apply_collision(mesh, catalog[name])
            eal.save_loaded_asset(mesh, False)
        log("collision only %d" % len(chosen()))
    else:
        parts = os.environ.get("FURNITURE_PART", "textures,materials,meshes").split(",")
        for part, fn in (("textures", do_textures), ("materials", do_materials), ("meshes", do_meshes)):
            if part in parts:
                fn()
    log("done ok")


try:
    main()
except Exception:
    log("FAILED\n" + traceback.format_exc())
