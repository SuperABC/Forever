# 把 make_props.py 生成的道具导入主工程(步骤见README.md)。按 props.json 里每件的类别(props.py 的 KINDS)放到各自文件夹：
#   网格      <folder><mesh>/<名字>                      一律按 props.json 的 nanite 开关；简单碰撞=collision(盒/胶囊)，complex=复杂碰撞当简单碰撞
#   材质实例  <folder><material>/<前缀><材质名>          参数来自 Furniture/materials.py(公式同家具)
#   主材质    /Game/Asset/Building/Material/M_BuildingPart  建筑部件：局部坐标三向投影 × 物体缩放(拉伸、移动都不变形不滑动)
#             /Game/Asset/Roadnet/Traffic/M_TrafficLamp       红绿灯灯片：发光 = LampColor × lerp(OffIntensity, OnIntensity, 逐实例数据0)
#             其余借家具的 /Game/Asset/Room/Material/M_Furniture、M_FurnitureGlass；贴图用 /Game/Asset/Room/Texture(缺的套从 FURN_TEX 导入)
#   props.py 的 EXISTING 里的材质名直接用工程里现成的材质实例。
# 运行(关掉编辑器；可重复运行，已存在则覆盖)：
#   set PROPS_DIR=<make_props.py的输出目录>      贴图目录用 FURN_TEX(默认 C:/Workspace/furn_work/Texture)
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

KINDS = {
    "fence": ("/Game/Asset/Zone/Mesh", "/Game/Asset/Zone/Material", "MI_"),
    "traffic": ("/Game/Asset/Roadnet/Traffic", "/Game/Asset/Roadnet/Traffic", "MI_"),
    "part": ("/Game/Asset/Building/Mesh", "/Game/Asset/Building/Material", "MI_Part_"),
}
EXISTING = {"BrickRed": "/Game/Asset/Building/Material/BrickRed", "Coping": "/Game/Asset/Building/Material/Coping"}
LAMPS = {"LampRed": (1.0, 0.04, 0.02), "LampYellow": (1.0, 0.55, 0.02), "LampGreen": (0.05, 1.0, 0.25)}
EXTRA = {"EpoxyGrey": dict(tex="Gloss", tint="7f858b", rough=1.6), "EpoxyGreen": dict(tex="Gloss", tint="4e7a5e", rough=1.6)}
ROOM_MAT, ROOM_TEX = "/Game/Asset/Room/Material", "/Game/Asset/Room/Texture"
PART_MASTER = "/Game/Asset/Building/Material/M_BuildingPart"
LAMP_MASTER = "/Game/Asset/Roadnet/Traffic/M_TrafficLamp"
TEMP = "/Game/Asset/_props_import"
SRC = os.environ.get("PROPS_DIR", ".")
TEX_SRC = os.environ.get("FURN_TEX", "C:/Workspace/furn_work/Texture")
EMISSIVE_NITS = 150.0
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
        eal.save_loaded_asset(self.m, False)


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
        s = g.node("TextureSampleParameter2D", -1050, i * 260, parameter_name=pname, texture=eal.load_asset(ROOM_TEX + "/" + default), sampler_type=getattr(E.MaterialSamplerType, stype))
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
    """红绿灯灯片(同旧的 /Game/Asset/TrafficLight/M_TrafficLamp)：灭的时候是暗的灯色，亮的时候发光。"""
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


def do_masters():
    # 主材质已经存在就不重建：M_BuildingPart 被组件默认楼梯网格、M_TrafficLamp 被红绿灯元素在构造函数里间接引用，
    # 编辑器进程里是常驻对象，清空节点会断言崩溃。真要改主材质：设 PROPS_REBUILD_MASTERS=1，并且先把那两处默认资产的
    # ConstructorHelpers 改成运行时加载(同 ForeverRoadnetFrameworkComponent::GenerateRoadnet 的做法)。
    rebuild = os.environ.get("PROPS_REBUILD_MASTERS", "") not in ("", "0")
    for path, fn in ((PART_MASTER, build_part_master), (LAMP_MASTER, build_lamp_master)):
        if rebuild or not eal.does_asset_exist(path):
            fn()
        else:
            log("master exists, skipped " + path)
    log("masters ok")


# -------------------------------------------------------------------- 贴图和材质实例
def do_textures():
    sets = {spec(m)["tex"] for k, m in used() if m not in EXISTING and m not in LAMPS}
    files = []
    for s in sorted(sets):
        for k in ("D", "N", "ORM"):
            if not eal.does_asset_exist("%s/T_%s_%s" % (ROOM_TEX, s, k)):
                files.append((os.path.join(TEX_SRC, "T_%s_%s.png" % (s, k)), "T_%s_%s" % (s, k)))
    if files:
        import_files(files, ROOM_TEX)
        for _, name in files:
            t = eal.load_asset(ROOM_TEX + "/" + name)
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
        return "%s/MI_TrafficLamp_%s" % (folder, name[4:])
    return "%s/%s%s" % (folder, prefix, name)


def new_mi(path):
    folder, name = path.rsplit("/", 1)
    return eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())


def do_materials():
    part_master = eal.load_asset(PART_MASTER)
    lamp_master = eal.load_asset(LAMP_MASTER)
    furn, glass_m = eal.load_asset(ROOM_MAT + "/M_Furniture"), eal.load_asset(ROOM_MAT + "/M_FurnitureGlass")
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
        else:
            s = spec(name)
            glass = s.get("glass") is not None
            mel.set_material_instance_parent(mi, glass_m if glass else (part_master if kind == "part" else furn))
            tex = s["tex"]
            info = tex_info.get(tex, {"size": 1.0, "mean": 1.0})
            tint = [v / info["mean"] for v in lin(s["tint"])]
            mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
            for p, k in (("BaseColorTexture", "D"), ("NormalTexture", "N"), ("ORMTexture", "ORM")):
                mel.set_material_instance_texture_parameter_value(mi, p, eal.load_asset("%s/T_%s_%s" % (ROOM_TEX, tex, k)))
            values = {"UVScale": 1.0 / info["size"], "RoughMul": s.get("rough", 1.0), "RoughAdd": s.get("rough_add", 0.0),
                      "NormalStrength": s.get("normal", 1.0), "Wear": s.get("wear", 0.0), "Emissive": s.get("emissive", 0.0) * EMISSIVE_NITS}
            if glass:
                values["Opacity"] = s["glass"]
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
    names = chosen()
    bad = []
    for start in range(0, len(names), 20):
        batch = names[start:start + 20]
        if eal.does_directory_exist(TEMP):
            eal.delete_directory(TEMP)
        import_files([(os.path.join(SRC, n + ".glb"), n) for n in batch], TEMP)
        for name in batch:
            info = catalog[name]
            mesh_dir = KINDS[info["kind"]][0]
            path, temp = "%s/%s" % (mesh_dir, name), "{0}/{1}/StaticMeshes/{1}".format(TEMP, name)
            if not eal.does_asset_exist(temp):
                bad.append(name + " (import)")
                continue
            if eal.does_asset_exist(path):
                eal.delete_asset(path)
            eal.rename_asset(temp, path)
            mesh = eal.load_asset(path)
            for i, slot in enumerate(mesh.static_materials):
                want = str(slot.material_slot_name)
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
            apply_collision(mesh, info)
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
    for d in {v[0] for v in KINDS.values()} | {v[1] for v in KINDS.values()}:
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
