# 导入夜空贴图、生成天穹材质(无界面UE Python)。先用make_night_sky.py生成贴图。
# 用法(关掉编辑器)：
#   set NIGHT_SKY_DIR=<make_night_sky.py的输出目录>
#   UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<绝对路径>/Tools/Internal/NightSky/build_night_sky.py" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志最后一行"NIGHTSKY done ok"才算成功。
#
# 产物(/Game/Asset/Core/Sky)：
#   Mesh/SM_SkyDome       天穹网格：从引擎的/Engine/EngineSky/SM_SkySphere复制一份(引擎内容运行时按路径加载不会被打包，
#                         放进/Game/Asset才会，DefaultGame.ini的DirectoriesToAlwaysCook)
#   Texture/T_NightStars  星图(经纬度HDR导入后是立方体贴图)
#   Texture/T_Moon        月面反照率
#   Material/M_NightSky   天穹材质：不受光、作为天空(Is Sky)、双面。
#     自发光 = 大气亮度(SkyAtmosphereViewLuminance) + 0号大气光的圆盘×SunDiskScale + 星星和月亮(自定义节点)。
#     天穹网格挡住了原来大气直接画天空的位置，所以大气和太阳圆盘要在材质里自己画；夜里0号光变成月光，
#     SunDiskScale=0关掉圆盘，月亮由自定义节点按月面贴图和月相画。
#   参数由UForeverSkyFrameworkComponent每帧写(ForeverSkyFrameworkComponent.md)：
#     NightFactor(0白天~1深夜)、StarBrightness、StarAxisX/Y/Z(天球坐标系三个轴在世界里的方向，Z=北天极，随纬度和恒星时变)、
#     MoonDirection/SunDirection(世界空间单位向量，从相机指向月亮/太阳)、MoonAngularRadius(弧度)、MoonBrightness、SunDiskScale。
import os

import unreal

SRC = os.environ.get("NIGHT_SKY_DIR", os.path.join(os.path.dirname(os.path.abspath(__file__)), "Texture"))
ROOT = "/Game/Asset/Core/Sky"
TEX = ROOT + "/Texture"
MAT = ROOT + "/Material/M_NightSky"

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(text):
    unreal.log_warning("NIGHTSKY " + text)


def import_texture(file_name, dest_name):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SRC, file_name)
    task.destination_path = TEX
    task.destination_name = dest_name
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = eal.load_asset(TEX + "/" + dest_name)
    if not tex:
        raise RuntimeError("import failed: " + file_name)
    return tex


CUSTOM_CODE = r"""
float3 v = -normalize(CamVec);
// 星星：视线换到天球坐标里再取样(天球的三个轴由C++按纬度和恒星时算好，星空绕北天极转)
float3 sv = float3(dot(v, StarX.xyz), dot(v, StarY.xyz), dot(v, StarZ.xyz));
float3 stars = TextureCubeSampleLevel(StarsTex, StarsTexSampler, sv, 0).rgb;
stars *= StarBrightness * NightFactor * saturate(v.z * 6.0 + 0.1);   // 贴近地平线变暗(大气消光)
// 月亮：圆盘内按球面法线和太阳方向算明暗(月相)，月面贴图给反照率；暗面留一点地照
float3 m = normalize(MoonDir.xyz);
float3 moon = 0;
float cosR = cos(MoonRadius);
if (dot(v, m) > cosR) {
    float3 up0 = abs(m.z) < 0.99 ? float3(0, 0, 1) : float3(1, 0, 0);
    float3 right = normalize(cross(up0, m));
    float3 up = cross(m, right);
    float2 uv = float2(dot(v, right), dot(v, up)) / sin(MoonRadius);
    float r2 = dot(uv, uv);
    if (r2 < 1.0) {
        float3 n = right * uv.x + up * uv.y - m * sqrt(1.0 - r2);
        float lit = saturate(dot(n, normalize(SunDir.xyz)));
        float alb = Texture2DSampleLevel(MoonTex, MoonTexSampler, uv * float2(0.5, -0.5) + 0.5, 0).r;
        float edge = saturate((1.0 - sqrt(r2)) * 60.0);
        moon = alb * (lit + 0.015) * MoonBrightness * edge * saturate(v.z * 10.0 + 0.2);
        stars *= 1.0 - edge;
    }
}
return stars + moon;
"""


def build_material(stars_tex, moon_tex):
    if eal.does_asset_exist(MAT):
        eal.delete_asset(MAT)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    m = tools.create_asset("M_NightSky", ROOT + "/Material", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("is_sky", True)
    m.set_editor_property("two_sided", True)

    def node(cls, x, y):
        return mel.create_material_expression(m, cls, x, y)

    def scalar(name, default, x, y):
        n = node(unreal.MaterialExpressionScalarParameter, x, y)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", default)
        return n

    def vector(name, default, x, y):
        n = node(unreal.MaterialExpressionVectorParameter, x, y)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", unreal.LinearColor(*default))
        return n

    def tex_obj(name, tex, x, y):
        n = node(unreal.MaterialExpressionTextureObjectParameter, x, y)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("texture", tex)
        return n

    view_lum = node(unreal.MaterialExpressionSkyAtmosphereViewLuminance, -600, -300)
    disk = node(unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, -600, -150)
    disk.set_editor_property("light_index", 0)
    disk_scale = scalar("SunDiskScale", 1.0, -600, -50)
    disk_mul = node(unreal.MaterialExpressionMultiply, -350, -150)
    mel.connect_material_expressions(disk, "", disk_mul, "A")
    mel.connect_material_expressions(disk_scale, "", disk_mul, "B")

    custom = node(unreal.MaterialExpressionCustom, -350, 200)
    custom.set_editor_property("code", CUSTOM_CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "NightStarsMoon")
    names = ["CamVec", "StarsTex", "MoonTex", "NightFactor", "StarBrightness", "StarX", "StarY", "StarZ",
             "MoonDir", "SunDir", "MoonRadius", "MoonBrightness"]
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)

    sources = {
        "CamVec": node(unreal.MaterialExpressionCameraVectorWS, -900, 100),
        "StarsTex": tex_obj("StarsTexture", stars_tex, -900, 180),
        "MoonTex": tex_obj("MoonTexture", moon_tex, -900, 260),
        "NightFactor": scalar("NightFactor", 0.0, -900, 340),
        "StarBrightness": scalar("StarBrightness", 8.0, -900, 420),
        "StarX": vector("StarAxisX", (1.0, 0.0, 0.0, 0.0), -1150, 460),
        "StarY": vector("StarAxisY", (0.0, 1.0, 0.0, 0.0), -1150, 520),
        "StarZ": vector("StarAxisZ", (0.0, 0.0, 1.0, 0.0), -1150, 580),
        "MoonDir": vector("MoonDirection", (0.0, 0.0, 1.0, 0.0), -900, 580),
        "SunDir": vector("SunDirection", (0.0, 0.0, -1.0, 0.0), -900, 700),
        "MoonRadius": scalar("MoonAngularRadius", 0.013, -900, 820),
        "MoonBrightness": scalar("MoonBrightness", 20.0, -900, 900),
    }
    for n in names:
        if not mel.connect_material_expressions(sources[n], "", custom, n):
            raise RuntimeError("connect failed: " + n)

    add1 = node(unreal.MaterialExpressionAdd, -150, -200)
    mel.connect_material_expressions(view_lum, "", add1, "A")
    mel.connect_material_expressions(disk_mul, "", add1, "B")
    add2 = node(unreal.MaterialExpressionAdd, 50, 0)
    mel.connect_material_expressions(add1, "", add2, "A")
    mel.connect_material_expressions(custom, "", add2, "B")
    mel.connect_material_property(add2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


def copy_dome():
    path = ROOT + "/Mesh/SM_SkyDome"
    if eal.does_asset_exist(path):
        log("dome exists " + path)
        return
    eal.make_directory(ROOT + "/Mesh")
    if not eal.duplicate_asset("/Engine/EngineSky/SM_SkySphere", path):
        raise RuntimeError("duplicate SM_SkySphere failed")
    eal.save_asset(path, only_if_is_dirty=False)
    log("dome copied " + path)


def main():
    copy_dome()
    stars = import_texture("T_NightStars.hdr", "T_NightStars")
    log("stars class " + stars.get_class().get_name())
    if not isinstance(stars, unreal.TextureCube):
        raise RuntimeError("T_NightStars is not a TextureCube: " + stars.get_class().get_name())
    stars.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_SKYBOX)
    eal.save_loaded_asset(stars, False)
    moon = import_texture("T_Moon.png", "T_Moon")
    moon.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_SKYBOX)
    eal.save_loaded_asset(moon, False)
    build_material(stars, moon)
    log("done ok")


main()
