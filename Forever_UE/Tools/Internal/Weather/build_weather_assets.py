# 创建/重建雨雪效果的全部资产(/Game/Asset/Effects/Weather)。先用 make_weather_textures.py 生成贴图。
# 用法(关掉编辑器和游戏)：
#   set WEATHER_TEX_DIR=<make_weather_textures.py 的输出目录>
#   UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本脚本绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
#   (不能用 -run=pythonscript：那种方式下导入贴图会崩在内容浏览器的同步上)
# 日志最后一行"[build_weather_assets] finished OK"才算成功。可重复运行：贴图覆盖导入，材质删掉重建，MPC 只追加参数。
# 着色器写错了这里不一定报，跑一次游戏在日志里搜"Failed to compile Material"。
#
# 产物：
#   MPC_Weather                   天气状态，C++(UForeverWeatherFrameworkComponent)每帧写，任何材质都可以读，见 MPC_SCALARS/MPC_VECTORS
#   Texture/T_*                   见 make_weather_textures.py
#   Material/M_WeatherGroundColor / M_WeatherGroundNormal / M_WeatherGroundRough
#                                 地面贴花：变湿、水坑、涟漪、积雪。延迟贴花一个材质只有一个不透明度，而颜色/法线/粗糙度要的不透明度各不相同
#                                 (水坑：粗糙度整个换掉，底色只压暗、还得透出地面；雪：粗糙度和底色整个换掉，法线只能叠一部分，见 weather_ground.hlsl)，
#                                 所以拆成三个，各写各的通道。
#   Material/M_WeatherRain        雨丝/雨幕(weather_rain.hlsl)
#   Material/M_WeatherSplash      雨点落地的水花(weather_splash.hlsl)
#   Material/M_WeatherSnow        雪花/雪幕(weather_snow.hlsl)
#   Material/M_WeatherLightning   闪电本体(一块立着的发光面片)
# 三个粒子材质都是受光的半透明(体积光照、逐顶点)：亮度跟着白天黑夜和路灯车灯走，不用自己配自发光。
# 粒子的位置全在顶点着色器里算，网格由 C++ 运行时生成，见 Source/Forever/Framework/ForeverWeatherFrameworkComponent.md。
import os

import unreal

ROOT = "/Game/Asset/Effects/Weather"
TEX = ROOT + "/Texture"
MAT = ROOT + "/Material"
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
SRC = os.environ.get("WEATHER_TEX_DIR", os.path.join(SCRIPT_DIR, "Texture"))

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
problems = []

F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
F4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4


def warn(msg):
    unreal.log_warning("[build_weather_assets] " + msg)


def fail(msg):
    problems.append(msg)
    unreal.log_warning("[build_weather_assets] PROBLEM: " + msg)


def set_prop(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as e:  # noqa
        fail("cannot set %s.%s: %s" % (obj.get_name(), name, str(e)[:150]))
        return False


def read_hlsl(name):
    with open(os.path.join(SCRIPT_DIR, name), "r", encoding="utf-8") as f:
        return f.read()


# ---------------------------------------------------------------------------------------------
# 贴图
# ---------------------------------------------------------------------------------------------
DATA = unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP   # 不压缩的 BGRA8，线性：存的是数据，不能有压缩噪声
GRAY = unreal.TextureCompressionSettings.TC_GRAYSCALE
WRAP = unreal.TextureAddress.TA_WRAP
CLAMP = unreal.TextureAddress.TA_CLAMP
TEXTURES = [
    # (名字, 压缩, 分组, 寻址)
    ("T_WeatherField", DATA, unreal.TextureGroup.TEXTUREGROUP_WORLD, WRAP),
    ("T_WeatherRipple", DATA, unreal.TextureGroup.TEXTUREGROUP_WORLD, WRAP),
    ("T_SnowDetail", DATA, unreal.TextureGroup.TEXTUREGROUP_WORLD, WRAP),
    ("T_RainStreak", GRAY, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
    ("T_RainSheet", GRAY, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
    ("T_RainSplash", GRAY, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
    ("T_SnowFlake", GRAY, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
    ("T_SnowSheet", GRAY, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
    ("T_LightningBolt", GRAY, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
    ("T_TrailFoot", DATA, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
    ("T_TrailTyre", DATA, unreal.TextureGroup.TEXTUREGROUP_EFFECTS, CLAMP),
]
# 不要多级渐远的贴图。脚印印章盖进痕迹图时只有 2x4 个像素大：带多级渐远的话取到的是整只鞋底的平均值(约一半深)，脚印就淡了；
# 不带时每个像素取的是它中心那一点的形状，踩实的地方是满深度。轮胎印横向本来就是满的，留着多级渐远把两道花纹沟抹匀。
NO_MIPS = {"T_TrailFoot"}


def import_textures():
    tasks = []
    for name, _, _, _ in TEXTURES:
        path = os.path.join(SRC, name + ".png")
        if not os.path.exists(path):
            fail("missing " + path)
            continue
        task = unreal.AssetImportTask()
        for key, value in dict(filename=path, destination_path=TEX, destination_name=name, replace_existing=True, automated=True, save=False).items():
            task.set_editor_property(key, value)
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    out = {}
    for name, compression, group, address in TEXTURES:
        tex = eal.load_asset(TEX + "/" + name)
        if not tex:
            fail("texture import failed " + name)
            continue
        set_prop(tex, "srgb", False)
        set_prop(tex, "compression_settings", compression)
        set_prop(tex, "lod_group", group)
        set_prop(tex, "address_x", address)
        set_prop(tex, "address_y", address)
        if name in NO_MIPS:
            set_prop(tex, "mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        eal.save_loaded_asset(tex, False)
        out[name] = tex
    warn("textures %d" % len(out))
    return out


# ---------------------------------------------------------------------------------------------
# MPC_Weather
# ---------------------------------------------------------------------------------------------
MPC_SCALARS = [
    "Rain",         # 现在下雨的强度(0~1，已平滑)
    "Snow",         # 现在下雪的强度(0~1)
    "Wetness",      # 露天表面的潮湿程度(0~1)：下雨后很快到1，雨停后慢慢干
    "Puddle",       # 积水程度(0~1)：比潮湿涨得慢、退得更慢；小雨涨不满
    "SnowCover",    # 积雪程度(0~1)
    "WeatherTime",  # 天气动画的时间(秒，随游戏暂停而停，每 3600 秒回绕)
    "WeatherDebug", # 调试显示(组件属性 debugView)：1=地面贴花直接画露天程度/坡度/是不是地形
]
MPC_VECTORS = [
    "WeatherWind",      # xy=雨雪被风带着走的水平速度(厘米/秒)
    "OcclusionCenter",  # 遮挡图：xy=中心的世界坐标(整数厘米) z=拍它的相机高度(厘米)
    "OcclusionInfo",    # x=遮挡图覆盖的边长(厘米) y=边上的像素数 z=有没有内容(0/1)
    "SkyInfo",          # 天空可见度图(四张斜向深度图)：x=覆盖的边长(厘米) y=边上的像素数 z=四张是不是都拍过了(0/1)
    "SkyCenter0",       # 各张图的拍摄相机位置 - (OcclusionCenter.xy, OcclusionCenter.z)，见 weather_ground.hlsl
    "SkyCenter1",
    "SkyCenter2",
    "SkyCenter3",
    "TrailInfo",        # 地面痕迹图(脚印、车辙，分几级，近处细远处粗)：x=最细一级覆盖的边长(厘米，每往上一级翻倍) y=边上的像素数 z=有几级(0=没有) w=窗口边上不用的宽度(厘米)
    "TrailCenter0",     # xy=第 0~3 级痕迹图的窗口中心 - OcclusionCenter.xy
    "TrailCenter1",
    "TrailCenter2",
    "TrailCenter3",
    "TerrainInfo",      # 地形图(每个格点的高度和平滑法线，贴花用它把地形像素的法线换成平滑的)：x,y=宽高(格点数) z=有没有(0/1)
    "WeatherAnchor",    # xy=遮挡图中心对 51200 厘米取模：(像素世界坐标-OcclusionCenter+它) 就是回绕的世界坐标，精度够用
    "WaterGrid",        # 水位图：xy=遮挡图中心-(0,0)格原点的世界坐标(厘米) z=每边格数 w=1/格边长
]


def build_mpc():
    path = ROOT + "/MPC_Weather"
    mpc = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if mpc is None:
        mpc = tools.create_asset("MPC_Weather", ROOT, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    # 材质按参数的内部编号引用参数集里的参数：已有的参数原样留着，只追加新的(同 WaterMaterial/build_water_assets.py)。
    old = {str(p.get_editor_property("parameter_name")): p for p in mpc.get_editor_property("scalar_parameters")}
    scalars = []
    for name in MPC_SCALARS:
        p = old.get(name)
        if p is None:
            p = unreal.CollectionScalarParameter()
            p.set_editor_property("parameter_name", name)
            p.set_editor_property("default_value", 0.0)
        scalars.append(p)
    set_prop(mpc, "scalar_parameters", scalars)
    old = {str(p.get_editor_property("parameter_name")): p for p in mpc.get_editor_property("vector_parameters")}
    vectors = []
    for name in MPC_VECTORS:
        p = old.get(name)
        if p is None:
            p = unreal.CollectionVectorParameter()
            p.set_editor_property("parameter_name", name)
            p.set_editor_property("default_value", unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
        vectors.append(p)
    set_prop(mpc, "vector_parameters", vectors)
    eal.save_asset(path)
    warn("saved MPC_Weather")
    return mpc


# ---------------------------------------------------------------------------------------------
# 材质图工具
# ---------------------------------------------------------------------------------------------
class Graph:
    def __init__(self, name):
        path = MAT + "/" + name
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        self.path = path
        self.m = tools.create_asset(name, MAT, unreal.Material, unreal.MaterialFactoryNew())
        self.y = -1200

    def node(self, cls, x=-900, **props):
        n = mel.create_material_expression(self.m, cls, x, self.y)
        self.y += 90
        for key, value in props.items():
            set_prop(n, key, value)
        return n

    def link(self, src, out, dst, pin):
        if not mel.connect_material_expressions(src, out, dst, pin):
            fail("%s: connect failed %s.%s -> %s.%s" % (self.m.get_name(), src.get_name(), out, dst.get_name(), pin))

    def prop(self, src, out, material_property):
        if not mel.connect_material_property(src, out, material_property):
            fail("%s: connect property failed %s" % (self.m.get_name(), str(material_property)))

    def scalar(self, name, default):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=default)

    def vector(self, name, default):
        # 向量参数默认输出只有 RGB，要 4 个分量得把 A 接上。
        n = self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*default))
        a = self.node(unreal.MaterialExpressionAppendVector, x=-700)
        self.link(n, "", a, "A")
        self.link(n, "A", a, "B")
        return a

    def collection(self, mpc, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=mpc, parameter_name=name)

    def texture_param(self, name, texture, sampler):
        return self.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name=name, texture=texture, sampler_type=sampler)

    def texture(self, texture, sampler):
        return self.node(unreal.MaterialExpressionTextureObject, texture=texture, sampler_type=sampler)

    def mask(self, src, out, channels, x=-100):
        n = self.node(unreal.MaterialExpressionComponentMask, x=x, r="r" in channels, g="g" in channels, b="b" in channels, a="a" in channels)
        self.link(src, out, n, "")
        return n

    def custom(self, name, code, inputs, output_type, outputs, x=-400):
        n = mel.create_material_expression(self.m, unreal.MaterialExpressionCustom, x, -600)
        set_prop(n, "description", name)
        set_prop(n, "code", code)
        set_prop(n, "output_type", output_type)
        items = []
        for input_name, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", input_name)
            items.append(ci)
        set_prop(n, "inputs", items)
        extra = []
        for output_name, kind in outputs:
            co = unreal.CustomOutput()
            co.set_editor_property("output_name", output_name)
            co.set_editor_property("output_type", kind)
            extra.append(co)
        set_prop(n, "additional_outputs", extra)
        for input_name, source in inputs:
            self.link(source, "", n, input_name)
        return n

    def finish(self):
        mel.layout_material_expressions(self.m)
        mel.recompile_material(self.m)
        eal.save_asset(self.path)
        warn("saved %s (%d nodes)" % (self.path, mel.get_num_material_expressions(self.m)))


LINEAR = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
LINEAR_GRAY = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE


# ---------------------------------------------------------------------------------------------
# 地面贴花
# ---------------------------------------------------------------------------------------------
def build_ground(kind, mpc, tex):
    g = Graph("M_WeatherGround" + kind)
    set_prop(g.m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)   # 先设混合模式：贴花域不接受不透明，顺序反了会报一次编译失败
    set_prop(g.m, "material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    set_prop(g.m, "tangent_space_normal", False)   # 法线直接给世界空间的

    world = g.node(unreal.MaterialExpressionWorldPosition)
    center = g.mask(g.collection(mpc, "OcclusionCenter"), "", "rgb", x=-700)
    rel = g.node(unreal.MaterialExpressionSubtract, x=-600)   # 大世界坐标 - 整数厘米的中心，结果精度够
    g.link(world, "", rel, "A")
    g.link(center, "", rel, "B")
    world_z = g.mask(world, "", "b", x=-700)
    inputs = [
        ("Rel", rel),
        ("WorldZ", world_z),
        ("Anchor", g.collection(mpc, "WeatherAnchor")),
        ("OccInfo", g.collection(mpc, "OcclusionInfo")),
        ("OccCenter", g.collection(mpc, "OcclusionCenter")),
        ("TerrainInfo", g.collection(mpc, "TerrainInfo")),
        ("WaterGrid", g.collection(mpc, "WaterGrid")),
        # 遮挡图和水位图是 C++ 运行时生成的，经材质实例的同名参数传进来；这里的默认贴图只为了让材质知道类型。
        ("Occ", g.texture_param("Occlusion", tex["T_WeatherField"], LINEAR)),
        ("WaterTex", g.texture_param("WaterLevels", tex["T_WeatherField"], LINEAR)),
        ("TerrainMap", g.texture_param("TerrainMap", tex["T_WeatherField"], LINEAR)),
        # 天空可见度图：四张斜向的深度图，同样由 C++ 运行时拍。
        ("Sky0", g.texture_param("SkyMap0", tex["T_WeatherField"], LINEAR)),
        ("Sky1", g.texture_param("SkyMap1", tex["T_WeatherField"], LINEAR)),
        ("Sky2", g.texture_param("SkyMap2", tex["T_WeatherField"], LINEAR)),
        ("Sky3", g.texture_param("SkyMap3", tex["T_WeatherField"], LINEAR)),
        ("SkyCenter0", g.collection(mpc, "SkyCenter0")),
        ("SkyCenter1", g.collection(mpc, "SkyCenter1")),
        ("SkyCenter2", g.collection(mpc, "SkyCenter2")),
        ("SkyCenter3", g.collection(mpc, "SkyCenter3")),
        ("SkyInfo", g.collection(mpc, "SkyInfo")),
        # 地面痕迹图(脚印、车辙)：ForeverTrailFrameworkComponent 的渲染目标，经天气组件设到材质实例上。
        # 分四级(32/64/128/256 米，分辨率一样)，各一张贴图、一个窗口中心。
        ("Trail0", g.texture_param("TrailMap0", tex["T_WeatherField"], LINEAR)),
        ("Trail1", g.texture_param("TrailMap1", tex["T_WeatherField"], LINEAR)),
        ("Trail2", g.texture_param("TrailMap2", tex["T_WeatherField"], LINEAR)),
        ("Trail3", g.texture_param("TrailMap3", tex["T_WeatherField"], LINEAR)),
        ("TrailInfo", g.collection(mpc, "TrailInfo")),
        ("TrailCenter0", g.collection(mpc, "TrailCenter0")),
        ("TrailCenter1", g.collection(mpc, "TrailCenter1")),
        ("TrailCenter2", g.collection(mpc, "TrailCenter2")),
        ("TrailCenter3", g.collection(mpc, "TrailCenter3")),
        ("Field", g.texture(tex["T_WeatherField"], LINEAR)),
        ("Ripple", g.texture(tex["T_WeatherRipple"], LINEAR)),
        ("SnowDetail", g.texture(tex["T_SnowDetail"], LINEAR)),
        ("Rain", g.collection(mpc, "Rain")),
        ("Wetness", g.collection(mpc, "Wetness")),
        ("Puddle", g.collection(mpc, "Puddle")),
        ("SnowCover", g.collection(mpc, "SnowCover")),
        ("Time", g.collection(mpc, "WeatherTime")),
        ("Debug", g.collection(mpc, "WeatherDebug")),
    ]
    surface = g.custom("WeatherSurface", read_hlsl("weather_ground.hlsl"), inputs, F4, [("NormalOut", F4), ("RoughOut", F4)])
    if kind == "Color":
        g.prop(g.mask(surface, "", "rgb"), "", unreal.MaterialProperty.MP_BASE_COLOR)
        g.prop(g.mask(surface, "", "a"), "", unreal.MaterialProperty.MP_OPACITY)
    elif kind == "Normal":
        g.prop(g.mask(surface, "NormalOut", "rgb"), "", unreal.MaterialProperty.MP_NORMAL)
        g.prop(g.mask(surface, "NormalOut", "a"), "", unreal.MaterialProperty.MP_OPACITY)
    else:
        g.prop(g.mask(surface, "RoughOut", "r"), "", unreal.MaterialProperty.MP_ROUGHNESS)
        g.prop(g.mask(surface, "RoughOut", "g"), "", unreal.MaterialProperty.MP_SPECULAR)
        g.prop(g.mask(surface, "RoughOut", "b"), "", unreal.MaterialProperty.MP_METALLIC)
        g.prop(g.mask(surface, "RoughOut", "a"), "", unreal.MaterialProperty.MP_OPACITY)
    g.finish()


# ---------------------------------------------------------------------------------------------
# 粒子材质(雨丝/水花/雪花)
# ---------------------------------------------------------------------------------------------
# 贴在三个粒子函数体末尾(return 之前)：天空有多亮。雨滴和雪花是透光的，看上去的亮度主要是它们透出来、反出来的天光，
# 只按"照在它身上的光"算会比雪地和天空都暗，雨丝在深色背景前看不见、雪花在雪地前像一粒粒灰尘。
# 太阳/月光和天光直接读引擎这一帧的值(同 WaterMaterial 的 light_block)，白天黑夜、阴晴自己跟着变；路灯车灯由受光的那部分负责。
# 太阳那部分乘 SunVisibility(太阳没被云挡住的比例，C++ 按云量给)：引擎的云影只作用在正常受光的表面上，这里读到的是没被云挡的照度。
GLOW = """
float3 glowDirect = ResolvedView.AtmosphereLightIlluminanceOnGroundPostTransmittance[0].rgb * max(ResolvedView.AtmosphereLightDirection[0].z, 0.0) * SunVisibility;
float4 glowUp = float4(0.0, 0.0, 1.0, 1.0);
float3 glowSky = float3(dot(View.SkyIrradianceEnvironmentMap[0], glowUp), dot(View.SkyIrradianceEnvironmentMap[1], glowUp), dot(View.SkyIrradianceEnvironmentMap[2], glowUp));
glowSky += float3(View.SkyIrradianceEnvironmentMap[3].z, View.SkyIrradianceEnvironmentMap[4].z, View.SkyIrradianceEnvironmentMap[5].z);
GlowOut = glowDirect / 3.14159265 * 0.5 + max(glowSky, 0.0) * ResolvedView.SkyLightColor.rgb;
"""

VEHICLE = [("VehCenter", (0.0, 0.0, 0.0, 0.0)), ("VehX", (0.0, 0.0, 0.0, 0.0)), ("VehY", (0.0, 0.0, 0.0, 0.0)), ("VehZ", (0.0, 0.0, 0.0, 0.0))]


def build_particle(name, hlsl, sprite, tint, glow_default, scalars, vectors, textures, tex):
    g = Graph(name)
    set_prop(g.m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    set_prop(g.m, "translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL)
    set_prop(g.m, "two_sided", True)

    local = g.node(unreal.MaterialExpressionPreSkinnedPosition)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    uv2 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
    seed = g.node(unreal.MaterialExpressionAppendVector, x=-700)
    g.link(uv1, "", seed, "A")
    g.link(uv2, "", seed, "B")
    inputs = [("LocalPos", local), ("UV0", uv0), ("Seed", seed)]
    for scalar_name, default in scalars:
        inputs.append((scalar_name, g.scalar(scalar_name, default)))
    for vector_name, default in vectors:
        inputs.append((vector_name, g.vector(vector_name, default)))
    for input_name, parameter_name in textures:
        inputs.append((input_name, g.texture_param(parameter_name, tex["T_WeatherField"], LINEAR)))
    inputs.append(("SunVisibility", g.scalar("SunVisibility", 1.0)))
    code = read_hlsl(hlsl)
    if code.count("return outPos - LocalPos;") != 1:
        fail(hlsl + ": expected exactly one final return")
    code = code.replace("return outPos - LocalPos;", GLOW + "return outPos - LocalPos;")
    vertex = g.custom(name[2:] + "Vertex", code, inputs, F3, [("AlphaOut", F1), ("UVOut", F2), ("GlowOut", F3)])
    g.prop(vertex, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    # 顶点阶段算出来的不透明度和贴图坐标插值给像素阶段
    alpha = g.node(unreal.MaterialExpressionVertexInterpolator, x=-150)
    g.link(vertex, "AlphaOut", alpha, "")
    uv = g.node(unreal.MaterialExpressionVertexInterpolator, x=-150)
    g.link(vertex, "UVOut", uv, "")
    sample = g.node(unreal.MaterialExpressionTextureSampleParameter2D, x=0, parameter_name="Sprite", texture=tex[sprite], sampler_type=LINEAR_GRAY)
    g.link(uv, "", sample, "UVs")
    opacity = g.node(unreal.MaterialExpressionMultiply, x=150)
    g.link(sample, "R", opacity, "A")
    g.link(alpha, "", opacity, "B")
    opacity2 = g.node(unreal.MaterialExpressionMultiply, x=300)
    g.link(opacity, "", opacity2, "A")
    g.link(g.scalar("Opacity", 1.0), "", opacity2, "B")
    g.prop(opacity2, "", unreal.MaterialProperty.MP_OPACITY)
    color = g.node(unreal.MaterialExpressionVectorParameter, x=150, parameter_name="Tint", default_value=unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    g.prop(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # 自发光 = 天空亮度 × Glow：透出来的天光(见 GLOW)。
    glow = g.node(unreal.MaterialExpressionVertexInterpolator, x=-150)
    g.link(vertex, "GlowOut", glow, "")
    emissive = g.node(unreal.MaterialExpressionMultiply, x=150)
    g.link(glow, "", emissive, "A")
    g.link(g.scalar("Glow", glow_default), "", emissive, "B")
    g.prop(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    g.finish()


def build_particles(tex):
    occlusion = [("OccRel", (0.0, 0.0, 0.0, 0.0)), ("OccInfo", (20480.0, 2048.0, 0.0, 0.0))]
    build_particle("M_WeatherRain", "weather_rain.hlsl", "T_RainStreak", (0.70, 0.74, 0.80), 0.45,
                   [("BoxSize", 2000.0), ("Intensity", 0.0)],
                   [("Offset", (0.0, 0.0, 0.0, 0.0)), ("CamMod", (0.0, 0.0, 0.0, 0.0)), ("Streak", (0.0, 0.0, -14.0, 0.25)),
                    ("Fade", (40.0, 160.0, 0.0, 0.0)), ("Atlas", (4.0, 1.0, 0.0, 0.0))] + occlusion + VEHICLE,
                   [("Occ", "Occlusion")], tex)
    build_particle("M_WeatherSplash", "weather_splash.hlsl", "T_RainSplash", (0.70, 0.74, 0.80), 0.45,
                   [("BoxSize", 4000.0), ("Intensity", 0.0), ("Time", 0.0), ("CompZ", 0.0)],
                   [("CamMod", (0.0, 0.0, 0.0, 0.0)), ("Shape", (11.0, 22.0, 0.26, 0.0)), ("WaterRel", (0.0, 0.0, 0.0, 0.0))] + occlusion,
                   [("Occ", "Occlusion"), ("WaterTex", "WaterLevels")], tex)
    build_particle("M_WeatherSnow", "weather_snow.hlsl", "T_SnowFlake", (0.90, 0.91, 0.93), 0.45,
                   [("BoxSize", 2000.0), ("Intensity", 0.0), ("Time", 0.0)],
                   [("Offset", (0.0, 0.0, 0.0, 0.0)), ("CamMod", (0.0, 0.0, 0.0, 0.0)), ("Shape", (1.4, 9.0, 90.0, 0.0)),
                    ("Fade", (10.0, 35.0, 0.0, 0.0)), ("Atlas", (4.0, 2.0, 0.0, 0.0))] + occlusion + VEHICLE,
                   [("Occ", "Occlusion")], tex)


# ---------------------------------------------------------------------------------------------
# 闪电本体：一块立着、朝向相机的面片(C++摆位置和大小)，不受光、叠加混合，亮度由 C++ 跟着闪的节奏写。
# ---------------------------------------------------------------------------------------------
LIGHTNING = """
// UV：x 横向，y 0=顶(云底) 1=底(地面)。Variant 选 4 条里的哪一条，Flip 左右翻转。
float u = Flip > 0.5 ? 1.0 - UV.x : UV.x;
float2 uv = float2((floor(Variant + 0.5) + lerp(0.004, 0.996, u)) * 0.25, UV.y);
float bolt = Texture2DSample(Bolt, BoltSampler, uv).r;
float top = smoothstep(0.0, 0.14, UV.y);                 // 顶端渐隐进云里
// Brightness 的单位是"当前曝光下的白"的倍数：除以曝光系数换成场景亮度。这样白天、夜里、屋里看到的闪电一样亮，
// 不会白天看不清、夜里连光晕带整块面片一起刷白。
return Color.rgb * (bolt * bolt * 0.85 + bolt * 0.15) * top * Brightness / max(Exposure, 1.0e-6);   // 芯比光晕亮得多
"""


def build_lightning(tex):
    g = Graph("M_WeatherLightning")
    set_prop(g.m, "blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    set_prop(g.m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    set_prop(g.m, "two_sided", True)
    set_prop(g.m, "use_translucency_vertex_fog", False)   # 几公里外、雨天的浓雾里也要看得见，远近的明暗由 C++ 按距离给
    inputs = [
        ("UV", g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)),
        ("Variant", g.scalar("Variant", 0.0)),
        ("Flip", g.scalar("Flip", 0.0)),
        ("Brightness", g.scalar("Brightness", 0.0)),
        ("Color", g.vector("Color", (0.75, 0.85, 1.0, 1.0))),
        ("Bolt", g.texture(tex["T_LightningBolt"], LINEAR_GRAY)),
        ("Exposure", g.node(unreal.MaterialExpressionEyeAdaptation)),
    ]
    emissive = g.custom("LightningBolt", LIGHTNING, inputs, F3, [])
    g.prop(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    g.finish()


def main():
    for directory in (ROOT, TEX, MAT):
        if not eal.does_directory_exist(directory):
            eal.make_directory(directory)
    tex = import_textures()
    if len(tex) != len(TEXTURES):
        warn("finished with %d problem(s), see PROBLEM lines above" % len(problems))
        return
    mpc = build_mpc()
    for kind in ("Color", "Normal", "Rough"):
        build_ground(kind, mpc, tex)
    if eal.does_asset_exist(MAT + "/M_WeatherGroundSurface"):   # 试过把法线和粗糙度并成一个，留下的
        eal.delete_asset(MAT + "/M_WeatherGroundSurface")
    build_particles(tex)
    build_lightning(tex)
    if problems:
        warn("finished with %d problem(s), see PROBLEM lines above" % len(problems))
    else:
        warn("finished OK")


try:
    main()
except Exception as e:  # noqa
    import traceback
    unreal.log_warning("[build_weather_assets] FAILED: " + traceback.format_exc())
