# 建/重建渐变模板材质(不用开编辑器)：车和市民流式生成/销毁渐显渐隐的 2 秒里，临时顶替原材质。
# 输出到 /Game/Asset/Core/Common/Material/Fade/：
#   M_Fade_Generic        通用模板，任意材质都能用(运行时按参数名和贴图认颜色等再填进来)
#   M_Fade_Gltf           引擎导入 glTF 用的父材质 M_Default 的副本
#   M_Fade_Mannequin / M_Fade_VehicleLamp   市民身体、车灯各自父材质的副本
#   MI_Fade_<种类>_<Opaque|Translucent>[_DS]   实际使用的实例：Opaque=顶替不透明/镂空材质，Translucent=顶替半透明材质，_DS=双面
# 每个模板都加了同一段渐变：
#   FadeHidden(自定义图元数据第1位，没写过是0) 0=完全显示 1=完全透明
#   不透明：OpacityMask = 抖动(1-FadeHidden) × 原来的镂空(FadeUseMask=1时)，阴影也跟着渐变
#   半透明：Opacity = 原来的不透明度 × (1-FadeHidden)
# 原材质一个都不改。运行时怎么选模板见 Source/Forever/Element/StreamFadeMaterials.md。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 FADEMATERIAL；最后一行是 "done ok"、并且日志里没有 "Failed to compile Material" 才算成功。可重复运行：副本每次从原材质重新复制。
import traceback

import unreal

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty
FOLDER = "/Game/Asset/Core/Common/Material/Fade"
HIDDEN_DATA_INDEX = 1  # 同 UStreamFadeComponent::kHiddenDataIndex

# 种类, 原父材质, 要哪些实例。新加一个之后要看画面：原材质的 OpacityMask 若开着"使用固定值"，副本不会渐变(见 StreamFadeMaterials.md)。
COPIES = [
    ("Gltf", "/InterchangeAssets/gltf/M_Default", ("Opaque", "Opaque_DS", "Translucent", "Translucent_DS")),
    ("Mannequin", "/Game/Asset/Core/Characters/Mannequins/Materials/M_Mannequin", ("Opaque",)),
    ("VehicleLamp", "/Game/Asset/Core/Vehicle/Material/M_VehicleLamp", ("Opaque",)),
]

# glTF 父材质的静态开关：几乎所有导入的材质都关掉这两项(运行时抄不了静态开关，模板照多数来)。其余"有没有某张贴图"的开关保持打开，
# 没有贴图的材质抄过来的是白图/平的法线，结果一样。
GLTF_SWITCHES_OFF = ("bHasIridescence", "bHasAnisotropyTextureAndOrRotation")

DITHER = """
// Dither 是引擎 DitherTemporalAA 的结果(大于 0.333 的像素留下)；两头直接给定，免得完全显示时漏点、完全透明时剩点。
float keep = Hidden <= 0.0 ? 1.0 : (Hidden >= 1.0 ? 0.0 : (Dither >= 0.333 ? 1.0 : 0.0));
float solid = UseMask > 0.5 ? (Mask >= Clip ? 1.0 : 0.0) : 1.0;
return keep * solid;
"""


def log(text):
    unreal.log_warning("FADEMATERIAL " + str(text))


def node(material, cls, x, y, **properties):
    result = mel.create_material_expression(material, cls, x, y)
    for name, value in properties.items():
        result.set_editor_property(name, value)
    return result


def scalar(material, name, default, x, y, primitive_index=None):
    result = node(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)
    if primitive_index is not None:
        result.set_editor_property("use_custom_primitive_data", True)
        result.set_editor_property("primitive_data_index", primitive_index)
    return result


def vector(material, name, default, x, y):
    return node(material, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*default))


def connect(source, output, target, pin):
    if not mel.connect_material_expressions(source, output, target, pin):
        raise RuntimeError("连不上 %s -> %s.%s" % (source.get_name(), target.get_name(), pin))


def output(source, pin, prop):
    if not mel.connect_material_property(source, pin, prop):
        raise RuntimeError("连不上输出 " + str(prop))


# 把渐变接到 OpacityMask 和 Opacity 上；原来这两个输入接着什么就保留什么。
def add_fade(material, opacity=None, mask=None):
    hidden = scalar(material, "FadeHidden", 0.0, 400, 900, HIDDEN_DATA_INDEX)
    use_mask = scalar(material, "FadeUseMask", 0.0, 400, 1000)
    clip = scalar(material, "FadeMaskClip", 0.333, 400, 1100)
    one = node(material, unreal.MaterialExpressionConstant, 400, 1200, r=1.0)
    if mask is None:
        mask = (mel.get_material_property_input_node(material, MP.MP_OPACITY_MASK), mel.get_material_property_input_node_output_name(material, MP.MP_OPACITY_MASK))
    if opacity is None:
        opacity = (mel.get_material_property_input_node(material, MP.MP_OPACITY), mel.get_material_property_input_node_output_name(material, MP.MP_OPACITY))

    dither = node(material, unreal.MaterialExpressionCustom, 800, 900, code=DITHER, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  description="StreamFadeDither")
    inputs = []
    for name in ("Hidden", "Dither", "Mask", "UseMask", "Clip"):
        custom = unreal.CustomInput()
        custom.set_editor_property("input_name", name)
        inputs.append(custom)
    dither.set_editor_property("inputs", inputs)
    connect(hidden, "", dither, "Hidden")
    visible = node(material, unreal.MaterialExpressionOneMinus, 600, 800)
    connect(hidden, "", visible, "")
    temporal = node(material, unreal.MaterialExpressionMaterialFunctionCall, 600, 700)
    temporal.set_material_function(unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    connect(visible, "", temporal, "Alpha Threshold")
    connect(temporal, "", dither, "Dither")
    connect(mask[0] or one, mask[1] if mask[0] else "", dither, "Mask")
    connect(use_mask, "", dither, "UseMask")
    connect(clip, "", dither, "Clip")
    output(dither, "", MP.MP_OPACITY_MASK)

    shown = node(material, unreal.MaterialExpressionOneMinus, 800, 1150)
    connect(hidden, "", shown, "")
    faded = node(material, unreal.MaterialExpressionMultiply, 1000, 1150)
    connect(opacity[0] or one, opacity[1] if opacity[0] else "", faded, "A")
    connect(shown, "", faded, "B")
    output(faded, "", MP.MP_OPACITY)


# 顶替的可能是骨骼网格、静态网格、布料、Nanite……：没勾用途的材质打包后会退成默认材质。
def set_usage(material):
    for name in ("used_with_skeletal_mesh", "used_with_morph_targets", "used_with_clothing", "used_with_nanite", "used_with_instanced_static_meshes"):
        material.set_editor_property(name, True)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("opacity_mask_clip_value", 0.5)  # 抖动的结果只有0和1


def finish(material, path):
    mel.recompile_material(material)
    if not eal.save_asset(path, False):
        raise RuntimeError("保存失败: " + path)
    log("built " + path)


def fresh(name):
    path = FOLDER + "/" + name
    return path, (eal.load_asset(path) if eal.does_asset_exist(path) else None)


def texture(material, name, default, sampler, uv, x, y):
    result = node(material, unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name,
                  texture=unreal.load_asset(default), sampler_type=sampler)
    connect(uv, "", result, "UVs")
    return result


def build_generic():
    path, existing = fresh("M_Fade_Generic")
    if existing:
        eal.delete_asset(path)  # 不在原来的上面改：已有的实例会跟着编译没接完的节点，刷一堆报错
    material = tools.create_asset("M_Fade_Generic", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    set_usage(material)

    WHITE = "/Engine/EngineResources/WhiteSquareTexture"
    LINEAR_WHITE = "/InterchangeAssets/gltf/Textures/T_White_Linear"  # 采样类型要和默认贴图的 sRGB 一致，不然编译不过
    S = unreal.MaterialSamplerType
    coord = node(material, unreal.MaterialExpressionTextureCoordinate, -1700, 0)
    tiling = scalar(material, "Tiling", 1.0, -1700, 100)
    uv = node(material, unreal.MaterialExpressionMultiply, -1500, 0)
    connect(coord, "", uv, "A")
    connect(tiling, "", uv, "B")

    def tinted(name, default, x, y, prop):
        tex = texture(material, name + "Texture", WHITE, S.SAMPLERTYPE_COLOR, uv, x, y)
        color = vector(material, name, default, x, y + 250)
        result = node(material, unreal.MaterialExpressionMultiply, x + 400, y)
        connect(tex, "RGB", result, "A")
        connect(color, "", result, "B")
        output(result, "", prop)

    tinted("BaseColor", (1, 1, 1, 1), -1200, -900, MP.MP_BASE_COLOR)
    tinted("Emissive", (0, 0, 0, 1), -1200, -400, MP.MP_EMISSIVE_COLOR)
    normal = texture(material, "NormalTexture", "/Engine/EngineMaterials/DefaultNormal", S.SAMPLERTYPE_NORMAL, uv, -1200, 100)
    # 没有法线贴图时(NormalAmount=0)直接用顶点法线：没展好UV的地方切线是乱的，连平的法线贴图都会照出条纹。
    flat = node(material, unreal.MaterialExpressionConstant3Vector, -1200, 350, constant=unreal.LinearColor(0, 0, 1, 1))
    amount = scalar(material, "NormalAmount", 0.0, -1200, 450)
    blend = node(material, unreal.MaterialExpressionLinearInterpolate, -800, 100)
    connect(flat, "", blend, "A")
    connect(normal, "RGB", blend, "B")
    connect(amount, "", blend, "Alpha")
    output(blend, "", MP.MP_NORMAL)

    # 贴图里取哪个通道由 <名字>Mask 决定(打包贴图的粗糙度、金属度在不同通道)。
    def channel(tex_name, mask_name, sampler, default_mask, x, y):
        tex = texture(material, tex_name, WHITE if sampler == S.SAMPLERTYPE_COLOR else LINEAR_WHITE, sampler, uv, x, y)
        mask = vector(material, mask_name, default_mask, x, y + 250)
        dot = node(material, unreal.MaterialExpressionDotProduct, x + 400, y)
        connect(tex, "RGBA", dot, "A")
        rgba = node(material, unreal.MaterialExpressionAppendVector, x + 250, y + 250)
        connect(mask, "", rgba, "A")
        connect(mask, "A", rgba, "B")
        connect(rgba, "", dot, "B")
        return dot

    for index, (name, prop) in enumerate((("Roughness", MP.MP_ROUGHNESS), ("Metallic", MP.MP_METALLIC))):
        sample = channel(name + "Texture", name + "Mask", S.SAMPLERTYPE_LINEAR_COLOR, (1, 0, 0, 0), -1200, 500 + index * 500)
        value = scalar(material, name, 0.5 if name == "Roughness" else 0.0, -800, 650 + index * 500)
        result = node(material, unreal.MaterialExpressionMultiply, -600, 500 + index * 500)
        connect(sample, "", result, "A")
        connect(value, "", result, "B")
        output(result, "", prop)

    sample = channel("OpacityTexture", "OpacityMaskChannel", S.SAMPLERTYPE_COLOR, (0, 0, 0, 1), -1200, 1500)
    value = scalar(material, "Opacity", 1.0, -800, 1650)
    opacity = node(material, unreal.MaterialExpressionMultiply, -600, 1500)
    connect(sample, "", opacity, "A")
    connect(value, "", opacity, "B")
    add_fade(material, opacity=(opacity, ""), mask=(sample, ""))
    finish(material, path)
    return material


def build_copy(kind, source):
    path, existing = fresh("M_Fade_" + kind)
    if existing:
        eal.delete_asset(path)
    material = eal.duplicate_asset(source, path)
    if not material:
        raise RuntimeError("复制失败: " + source)
    if material.get_editor_property("use_material_attributes"):
        raise RuntimeError(source + " 用的是 Material Attributes，这里没处理")
    add_fade(material)
    set_usage(material)
    finish(material, path)
    return material


def build_instance(kind, variant, parent):
    name = "MI_Fade_%s_%s" % (kind, variant)
    path, instance = fresh(name)
    if not instance:
        instance = tools.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(instance, parent)
    overrides = instance.get_editor_property("base_property_overrides")
    overrides.set_editor_property("override_blend_mode", True)
    overrides.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT if variant.startswith("Translucent") else unreal.BlendMode.BLEND_MASKED)
    if kind in ("Generic", "Gltf"):  # 其它副本照原材质的单/双面
        overrides.set_editor_property("override_two_sided", True)
        overrides.set_editor_property("two_sided", variant.endswith("_DS"))
    instance.set_editor_property("base_property_overrides", overrides)
    if kind == "Gltf":
        for switch in GLTF_SWITCHES_OFF:
            mel.set_material_instance_static_switch_parameter_value(instance, switch, False)
    mel.update_material_instance(instance)
    if not eal.save_asset(path, False):
        raise RuntimeError("保存失败: " + path)
    log("built " + path)


def main():
    variants = ("Opaque", "Opaque_DS", "Translucent", "Translucent_DS")
    parents = [("Generic", build_generic(), variants)]
    parents += [(kind, build_copy(kind, source), wanted) for kind, source, wanted in COPIES]
    for kind, parent, wanted in parents:
        for variant in wanted:
            build_instance(kind, variant, parent)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
