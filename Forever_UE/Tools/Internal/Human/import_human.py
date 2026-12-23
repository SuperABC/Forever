# 把 make_human.py 生成的人物素体导入 Sample mod 的插件(无界面，在主工程的编辑器里跑，把插件内容目录挂成 /Sample)：
#   /Sample/Human/Mesh/SKM_Human_Male、SKM_Human_Female      骨骼网格(3 级 LOD，变形目标 Immature、ChildFace)
#   /Sample/Human/Mesh/SK_Human                              骨架(mod 自己的一份；骨骼名、层级同主程序的 SK_Mannequin)
#   物理资产：不带(2026-12-23)。导入时自动生成的那份会被删掉，主程序做布娃娃时借默认身体的，见 drop_physics
#   /Sample/Human/Texture/T_Human_Male_D、T_Human_Female_D、T_Human_Eye
#   /Sample/Human/Material/M_Human_Skin、M_Human_Hair、M_Human_Eye 和各自的材质实例(皮肤、头发、眼睛都是男女各一个)
# mod 的资产不能引用主程序 /Game 下的资产，所以骨架、物理资产、材质、贴图全在插件里。主程序运行时核对骨骼一致后直接拿网格当角色，
# 见 Forever_Mod/Sample/Cpp/Sample/scheduler_sample.md。重复运行时原地覆盖。
# 运行(关掉编辑器)：
#   set HUMAN_DIR=<make_human.py 的输出目录，默认 Saved/Human/out>
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 HUMAN；最后一行是 "done ok" 才算成功。
import json
import os
import traceback

import unreal

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.environ.get("HUMAN_DIR", os.path.join(HERE, "..", "..", "..", "Saved", "Human", "out")).replace("\\", "/")
SAMPLE_CONTENT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", "Forever_Mod", "Sample", "UE", "Sample", "Plugins", "Sample", "Content")).replace("\\", "/")
unreal.ForeverAssetTools.mount_content("/Sample/", SAMPLE_CONTENT)
DEST = "/Sample/Human"
SKELETON = DEST + "/Mesh/SK_Human"
LODS = [(0.42, 0.35), (0.17, 0.12)]            # (保留的三角形比例, 屏幕占比)；角色的 LOD 实际由代码按距离强制


def log(text):
    unreal.log_warning("HUMAN " + str(text))


def cls(path):
    return str(eal.find_asset_data(path).asset_class_path.asset_name)


def import_file(file, folder, pipelines=None):
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    if pipelines:
        params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(p.get_path_name()) for p in pipelines])
    manager.import_asset(folder, unreal.InterchangeManager.create_source_data(file), params)


def texture(name, srgb=True):
    import_file(SRC + "/" + name + ".png", DEST + "/Texture")
    t = eal.load_asset(DEST + "/Texture/" + name)
    if t is None:
        raise RuntimeError("texture import failed: " + name)
    t.set_editor_property("srgb", srgb)
    eal.save_loaded_asset(t, False)
    return t


def master(name, build):
    """母材质：没有就建，已经有了就原样留着。要改母材质的节点图：关着编辑器把插件里 Content/Human/Material/<名字>.uasset 删掉，再跑本脚本。"""
    path = DEST + "/Material/" + name
    if eal.does_asset_exist(path):
        log("%s exists, kept" % name)
        return eal.load_asset(path)
    m = tools.create_asset(name, DEST + "/Material", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property("used_with_skeletal_mesh", True)
    m.set_editor_property("used_with_morph_targets", True)
    build(m)
    mel.recompile_material(m)
    if not eal.save_asset(path, False):
        raise RuntimeError("save failed: " + path)
    return m


def node(m, kind, x, y, **props):
    n = mel.create_material_expression(m, kind, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def build_masters(tex_skin, tex_eye):
    """参数名照渐隐模板认得的来起(BaseColorTexture / Tint / Roughness)，市民渐显渐隐时颜色才对。"""
    E, P = unreal, unreal.MaterialProperty

    def skin(m):      # 肤色 Tint 乘贴图(贴图上画的是眉毛、嘴唇、眼线，其余全白)；贴图 A 通道 = 粗糙度
        tex = node(m, E.MaterialExpressionTextureSampleParameter2D, -700, -100, parameter_name="BaseColorTexture", texture=tex_skin)
        tint = node(m, E.MaterialExpressionVectorParameter, -700, -350, parameter_name="Tint", default_value=E.LinearColor(0.78, 0.58, 0.47, 1))
        mul = node(m, E.MaterialExpressionMultiply, -350, -250)
        mel.connect_material_expressions(tint, "", mul, "A")
        mel.connect_material_expressions(tex, "RGB", mul, "B")
        mel.connect_material_property(mul, "", P.MP_BASE_COLOR)
        mel.connect_material_property(tex, "A", P.MP_ROUGHNESS)
        spec = node(m, E.MaterialExpressionConstant, -350, 100, r=0.35)
        mel.connect_material_property(spec, "", P.MP_SPECULAR)

    def hair(m):      # 一个颜色
        tint = node(m, E.MaterialExpressionVectorParameter, -500, -200, parameter_name="Tint", default_value=E.LinearColor(0.07, 0.05, 0.04, 1))
        rough = node(m, E.MaterialExpressionScalarParameter, -500, 50, parameter_name="Roughness", default_value=0.5)
        mel.connect_material_property(tint, "", P.MP_BASE_COLOR)
        mel.connect_material_property(rough, "", P.MP_ROUGHNESS)

    def eye(m):       # 贴图 A 通道是虹膜区域，IrisTint 给虹膜染色(白=用贴图本来的棕色)；加一点自发光，眼窝里不至于发黑
        tex = node(m, E.MaterialExpressionTextureSampleParameter2D, -900, -100, parameter_name="BaseColorTexture", texture=tex_eye)
        iris = node(m, E.MaterialExpressionVectorParameter, -900, -350, parameter_name="IrisTint", default_value=E.LinearColor(1, 1, 1, 1))
        lerp = node(m, E.MaterialExpressionLinearInterpolate, -620, -300, const_a=1.0)
        mel.connect_material_expressions(iris, "", lerp, "B")
        mel.connect_material_expressions(tex, "A", lerp, "Alpha")
        mul = node(m, E.MaterialExpressionMultiply, -400, -200)
        mel.connect_material_expressions(lerp, "", mul, "A")
        mel.connect_material_expressions(tex, "RGB", mul, "B")
        mel.connect_material_property(mul, "", P.MP_BASE_COLOR)
        glow = node(m, E.MaterialExpressionScalarParameter, -620, 150, parameter_name="Glow", default_value=0.08)
        emi = node(m, E.MaterialExpressionMultiply, -400, 100)
        mel.connect_material_expressions(mul, "", emi, "A")
        mel.connect_material_expressions(glow, "", emi, "B")
        mel.connect_material_property(emi, "", P.MP_EMISSIVE_COLOR)
        rough = node(m, E.MaterialExpressionScalarParameter, -400, 300, parameter_name="Roughness", default_value=0.22)
        mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    return master("M_Human_Skin", skin), master("M_Human_Hair", hair), master("M_Human_Eye", eye)


def instance(name, parent, vectors=None, textures=None):
    path = DEST + "/Material/" + name
    if eal.does_asset_exist(path):
        mi = eal.load_asset(path)
        mel.clear_all_material_instance_parameters(mi)
    else:
        mi = tools.create_asset(name, DEST + "/Material", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1))
    for k, v in (textures or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, k, v)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    return mi


def import_mesh(info, mats):
    name = info["mesh"]
    folder = DEST + "/Mesh"
    # 骨架：插件里还没有 SK_Human 就让这次导入新建一个再改名；已经有了(第二个网格、或重复运行)就指定用它。
    skeleton = eal.load_asset(SKELETON) if eal.does_asset_exist(SKELETON) else None
    assets = eal.load_asset("/Interchange/Pipelines/DefaultGLTFAssetsPipeline")
    gltf = eal.load_asset("/Interchange/Pipelines/DefaultGLTFPipeline")
    if assets is None or gltf is None:
        raise RuntimeError("interchange default glTF pipelines not found")
    common = assets.get_editor_property("common_skeletal_meshes_and_animations_properties")
    old = common.get_editor_property("skeleton")
    common.set_editor_property("skeleton", skeleton)          # 只改内存里的管线对象，不保存
    try:
        import_file(SRC + "/" + name + ".glb", folder, [assets, gltf])
    finally:
        common.set_editor_property("skeleton", old)
    # 导入的东西会落在 <folder>/<文件名>/<类型>/ 这样的子目录里：按类型找出来，挪到 folder 下的固定名字(已有的先删)，其余的(占位材质)连子目录一起删。
    found = [p for p in eal.list_assets(folder, True, False) if p.split(".")[0] not in (SKELETON, folder + "/SKM_Human_Male", folder + "/SKM_Human_Female",
                                                                                 folder + "/SKM_Human_Male_PhysicsAsset", folder + "/SKM_Human_Female_PhysicsAsset")]
    log("imported: " + ", ".join("%s:%s" % (p.rsplit("/", 1)[1].split(".")[0], cls(p)) for p in found))

    def only(kind):
        hits = [p.split(".")[0] for p in found if cls(p) == kind]
        if len(hits) > 1:
            raise RuntimeError("expected at most one %s: %s" % (kind, hits))
        return hits[0] if hits else None

    def move(src, dst):
        if src == dst:
            return
        if eal.does_asset_exist(dst):
            eal.delete_asset(dst)
        if not eal.rename_asset(src, dst):
            raise RuntimeError("rename failed: %s -> %s" % (src, dst))
        eal.save_asset(dst, False)
    new_mesh, new_physics, new_skeleton = only("SkeletalMesh"), only("PhysicsAsset"), only("Skeleton")
    if new_mesh is None:
        raise RuntimeError("no skeletal mesh imported")
    if skeleton is None:
        if new_skeleton is None:
            raise RuntimeError("expected the import to create a skeleton")
        move(new_skeleton, SKELETON)
    elif new_skeleton is not None:
        raise RuntimeError("import created a new skeleton instead of using SK_Human: " + new_skeleton)
    dest = folder + "/" + name
    move(new_mesh, dest)
    mesh = eal.load_asset(dest)
    if mesh is None:
        raise RuntimeError("mesh not found after moving: " + dest)
    used = mesh.get_editor_property("skeleton")
    if used is None or used.get_path_name().split(".")[0] != SKELETON:
        raise RuntimeError("mesh skeleton is %s" % (used.get_path_name() if used else None))
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    bones = [str(b) for b in modifier.get_all_bone_names()]
    if sorted(bones) != sorted(info["bones"]):
        raise RuntimeError("bones differ: %s" % sorted(set(bones) ^ set(info["bones"])))
    morphs = sorted(str(n) for n in mesh.get_all_morph_target_names())
    if morphs != sorted(info["morphs"]):
        raise RuntimeError("morph targets %s want %s" % (morphs, info["morphs"]))
    slots = mesh.get_editor_property("materials")
    names = []
    for i in range(len(slots)):
        m = slots[i]
        slot = str(m.get_editor_property("material_slot_name"))
        names.append(slot)
        m.set_editor_property("material_interface", mats["Hair"] if slot == "Hair" else mats["Eye"] if slot == "Eye" else mats["Skin"])
        slots[i] = m
    mesh.set_editor_property("materials", slots)
    if names != info["slots"]:
        raise RuntimeError("slots %s want %s" % (names, info["slots"]))
    if not unreal.ForeverAssetTools.generate_skeletal_lods(mesh, [p for p, _ in LODS], [z for _, z in LODS]):
        raise RuntimeError("generate_skeletal_lods failed")
    eal.save_asset(dest, False)
    drop_physics(dest)                                       # 自动生成的物理资产不要(它还在下面要删的子目录里)
    if eal.does_directory_exist(folder + "/" + name):        # 导入时的子目录：里面只剩占位材质和自动生成的物理资产
        eal.delete_directory(folder + "/" + name)
    sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    b = mesh.get_bounds()
    log("%s lods=%s slots=%d morphs=%s physics=%s bounds top=%.1f" % (
        name, [sub.get_num_verts(mesh, i) for i in range(sub.get_lod_count(mesh))], len(names), morphs,
        mesh.get_editor_property("physics_asset").get_name() if mesh.get_editor_property("physics_asset") else None, b.origin.z + b.box_extent.z))


def drop_physics(dest):
    """网格不带自己的物理资产(2026-12-23)。UE 导入时自动生成的那份很粗：刚体少(没有脚、锁骨、脖子，女的连小臂都没有)，
    关节全是默认的限制(没有按膝、肘各自的活动范围调)，被打死倒地时像僵硬的人偶。不带的话，主程序做布娃娃时借默认身体的物理资产
    (骨骼名、层级、参考姿势都照搬 Mannequin，所以对得上，见 Source/Forever/Player/ForeverCharacter.md"布娃娃")。
    以后想让它自带：在物理资产编辑器里调好一份、挂回网格的"物理资产"栏，并去掉这一步。"""
    mesh = eal.load_asset(dest)
    if mesh is None:
        raise RuntimeError("mesh not found: " + dest)
    if mesh.get_editor_property("physics_asset") is not None:
        mesh.set_editor_property("physics_asset", None)
        eal.save_loaded_asset(mesh, False)
    if eal.does_asset_exist(dest + "_PhysicsAsset"):         # 以前导入留下的
        if not eal.delete_asset(dest + "_PhysicsAsset"):
            raise RuntimeError("could not delete " + dest + "_PhysicsAsset")


def main():
    if os.environ.get("HUMAN_ONLY", "") == "physics":        # 只把现有两个网格的物理资产去掉，不重新导入
        for name in ("SKM_Human_Male", "SKM_Human_Female"):
            drop_physics(DEST + "/Mesh/" + name)
            log("%s physics=%s" % (name, eal.load_asset(DEST + "/Mesh/" + name).get_editor_property("physics_asset")))
        log("done ok")
        return
    infos = json.load(open(SRC + "/human.json", encoding="utf-8"))
    tex = {sex: texture(info["texture"]) for sex, info in infos.items()}
    eye_tex = texture("T_Human_Eye")
    skin, hair, eye = build_masters(next(iter(tex.values())), eye_tex)
    for sex, info in infos.items():
        cap = sex.capitalize()
        mats = {"Skin": instance("MI_Human_Skin_" + cap, skin, {"Tint": info["skin"]}, {"BaseColorTexture": tex[sex]}),
                "Hair": instance("MI_Human_Hair_" + cap, hair, {"Tint": info["hair"]}),
                "Eye": instance("MI_Human_Eye_" + cap, eye, {"IrisTint": info["iris"]}, {"BaseColorTexture": eye_tex})}
        import_mesh(info, mats)
    # 核对：mod 的骨架和主程序的人物骨架骨骼名一致(主程序运行时也会查，这里早点发现)。
    theirs = unreal.SkeletonModifier()
    theirs.set_skeletal_mesh(eal.load_asset("/Game/Asset/Characters/Mannequins/Meshes/SKM_Manny_Simple"))
    ours = unreal.SkeletonModifier()
    ours.set_skeletal_mesh(eal.load_asset(DEST + "/Mesh/SKM_Human_Male"))
    a, b = sorted(str(x) for x in theirs.get_all_bone_names()), sorted(str(x) for x in ours.get_all_bone_names())
    if a != b:
        raise RuntimeError("bones differ from the main program's character skeleton: %s" % sorted(set(a) ^ set(b)))
    eal.save_directory(DEST, False, True)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
