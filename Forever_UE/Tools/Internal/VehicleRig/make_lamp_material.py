# 建/重建载具车灯材质(不用开编辑器)：
#   /Game/Asset/Core/Vehicle/Material/M_VehicleLamp  父材质：不透明、默认光照、双面。
#       BaseColor = Color*0.6
#       Emissive  = Color * Strength * Lerp(1, Brightness, UseBrightness)
#       Brightness 读网格组件的自定义图元数据第0位：载具蓝图在 SetLightBrightness 事件里用 SetCustomPrimitiveDataFloat(0, 亮度) 写，没写过是0=不亮。
#       UseBrightness=0 的实例不看亮度、一直亮：给 mod 只给网格的线路车(没有蓝图，没人写亮度)，白天环境亮看不出来，晚上显出来。
#   材质实例(Color / Strength / UseBrightness)：
#       MI_VehicleLamp_Head        前灯：暖白 400，受亮度控制
#       MI_VehicleLamp_Tail        尾灯：红 5，受亮度控制(夜里自动曝光很高，80、20 都过曝被色调映射成橙色)
#       MI_VehicleLamp_Red         红色航行灯/防撞灯(飞机左翼尖、船左舷)：红 150，受亮度控制
#       MI_VehicleLamp_Green       绿色航行灯(飞机右翼尖、船右舷)：绿 150，受亮度控制
#       MI_VehicleLamp_HeadAlways  前灯，常亮(只给网格的车)
#       MI_VehicleLamp_TailAlways  尾灯，常亮(只给网格的车)
# 灯罩网格(Tools/Internal/Props 建的 SM_*_Lamps 和车体里的灯面)用这几个材质实例，运行时不建动态材质，见 Source/Forever/Element/VehicleElement.md "车灯"。
# 为什么不用模型原来的灯罩材质：大多是半透明玻璃(glTF MI_Default_Blend_DS)，自发光被很低的不透明度压掉，调多大都看不出来(2026-12-12)。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 LAMPMATERIAL；最后一行是 "done ok" 才算成功。可重复运行(已有的资产清空节点/改参数，不新建)。
import traceback

import unreal

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MASTER_FOLDER = "/Game/Asset/Core/Vehicle/Material"
FOLDER = "/Game/Asset/Basic/Vehicle/Material"  # the MI_VehicleLamp_* instances are Basic-only
WHITE = unreal.LinearColor(1.0, 0.95, 0.85, 1.0)
RED = unreal.LinearColor(1.0, 0.0, 0.0, 1.0)  # 不带绿：带一点绿，亮度一高色调映射就把它推成橙色(2026-12-13)
GREEN = unreal.LinearColor(0.02, 1.0, 0.1, 1.0)

# 名字, 颜色, Strength, UseBrightness
INSTANCES = [
    ("MI_VehicleLamp_Head", WHITE, 400.0, 1.0),
    ("MI_VehicleLamp_Tail", RED, 5.0, 1.0),
    ("MI_VehicleLamp_Red", RED, 150.0, 1.0),
    ("MI_VehicleLamp_Green", GREEN, 150.0, 1.0),
    ("MI_VehicleLamp_HeadAlways", WHITE, 400.0, 0.0),
    ("MI_VehicleLamp_TailAlways", RED, 40.0, 0.0),
]


def log(text):
    unreal.log_warning("LAMPMATERIAL " + str(text))


def scalar(material, name, x, y, default=0.0, primitive_index=None):
    node = mel.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    if primitive_index is not None:
        node.set_editor_property("use_custom_primitive_data", True)
        node.set_editor_property("primitive_data_index", primitive_index)
    return node


def build_parent():
    path = MASTER_FOLDER + "/M_VehicleLamp"
    if eal.does_asset_exist(path):
        material = eal.load_asset(path)
        mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_VehicleLamp", MASTER_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("used_with_skeletal_mesh", True)

    color = mel.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -900, -100)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", WHITE)
    strength = scalar(material, "Strength", -900, 100, default=100.0)
    brightness = scalar(material, "Brightness", -900, 200, primitive_index=0)
    use_brightness = scalar(material, "UseBrightness", -900, 300, default=1.0)

    lerp = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -650, 220)
    lerp.set_editor_property("const_a", 1.0)
    mel.connect_material_expressions(brightness, "", lerp, "B")
    mel.connect_material_expressions(use_brightness, "", lerp, "Alpha")
    scaled = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -450, 150)
    mel.connect_material_expressions(strength, "", scaled, "A")
    mel.connect_material_expressions(lerp, "", scaled, "B")
    emissive = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -250, 50)
    mel.connect_material_expressions(color, "", emissive, "A")
    mel.connect_material_expressions(scaled, "", emissive, "B")
    mel.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    base = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -250, -150)
    base.set_editor_property("const_b", 0.6)
    mel.connect_material_expressions(color, "", base, "A")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -250, 250)
    rough.set_editor_property("r", 0.25)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(material)
    if not eal.save_asset(path, False):
        raise RuntimeError("保存失败: " + path)
    return material


def build_instance(name, parent, color, strength, use_brightness):
    path = FOLDER + "/" + name
    if eal.does_asset_exist(path):
        mi = eal.load_asset(path)
        mel.clear_all_material_instance_parameters(mi)  # 去掉旧版本的参数(HeadStrength/TailRole等)
    else:
        mi = tools.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_vector_parameter_value(mi, "Color", color)
    mel.set_material_instance_scalar_parameter_value(mi, "Strength", strength)
    mel.set_material_instance_scalar_parameter_value(mi, "UseBrightness", use_brightness)
    mel.update_material_instance(mi)
    if not eal.save_asset(path, False):
        raise RuntimeError("保存失败: " + path)
    log("built %s (Strength %s, UseBrightness %s)" % (path, strength, use_brightness))


def main():
    parent = build_parent()
    log("built %s/M_VehicleLamp" % FOLDER)
    for name, color, strength, use_brightness in INSTANCES:
        build_instance(name, parent, color, strength, use_brightness)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
