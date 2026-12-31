# 创建/重建水面相关资产(都在 /Game/Asset/Core/Terrain/Water/)：
#   MPC_Water        C++每帧写的参数(时间、浪幅、相机所在格4个角的水位和浪幅、光照、水的光学参数)，见build_mpc里的清单
#   MF_WaterSurface  材质函数：世界坐标+浪幅系数+层数 -> 水面高度、顶点偏移、法线。别的材质(包括mod的)要跟着水面起伏就调它
#   M_WaterSurface   水面材质=引擎Water插件的Water_Material复制一份，在最后接上我们的波浪(顶点偏移+法线)
#   MI_WaterSurface  水面网格实际用的实例=插件的Water_Material_CustomMesh复制一份、父级改成M_WaterSurface；mod做自己的水就继承它
#   PP_Underwater    水下后处理：视线起点(近裁切面上的点)在水面下的像素，按水中路径做吸收+雾
# 波浪表达式只有一份：Source/Forever/Water/WaterWave.inc(C++的水面查询也#include它)，本脚本把它的文本贴进材质的Custom节点。
# 改了波形(.inc)之后重跑本脚本即可。可重复运行：已存在的资产会清空/删掉后重建。
# 运行(先编译好Forever_UE，关掉打开着的编辑器)：见同目录README.md。
# 注意：命令行里print不显示，日志用unreal.log_warning；uproject要用绝对路径。
import os
import re
import unreal

PACKAGE_DIR = "/Game/Asset/Core/Terrain/Water"
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
INC_PATH = os.path.normpath(os.path.join(SCRIPT_DIR, "..", "..", "..", "Source", "Forever", "Water", "WaterWave.inc"))

mel = unreal.MaterialEditingLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
problems = []


def warn(msg):
    unreal.log_warning("[build_water_assets] " + msg)


def fail(msg):
    problems.append(msg)
    unreal.log_warning("[build_water_assets] PROBLEM: " + msg)


# ---------------------------------------------------------------------------------------------
# 把 WaterWave.inc 的函数体"内联"成HLSL代码块：x/y/t/iterations换成给定表达式，末尾的return换成给out变量赋值。
# Custom节点里没法定义函数，所以每次求值都贴一份(用花括号隔离局部变量)。
# ---------------------------------------------------------------------------------------------
def load_wave_body():
    with open(INC_PATH, "r", encoding="utf-8") as f:
        text = f.read()
    # 去掉整行注释(里面的x,y会被下面的替换误伤，虽然无害)
    lines = [l for l in text.splitlines() if not l.strip().startswith("//")]
    body = "\n".join(lines)
    if "return " not in body:
        raise RuntimeError("WaterWave.inc has no return statement")
    return body


WAVE_BODY = load_wave_body()
_block_counter = [0]


def wave_const(name):
    m = re.search(r"const float %s = ([0-9.]+)f;" % name, WAVE_BODY)
    if m is None:
        raise RuntimeError("WaterWave.inc has no constant %s" % name)
    return m.group(1)


# ---------------------------------------------------------------------------------------------
# 逐像素法线(对应原版normal()：同一个波浪函数算到36层，在相邻三点求值做差分)。
# 和wave_block的区别只在算法上，结果是同一个函数的导数，常数直接从WaterWave.inc里读：
#   三个采样点合在一个循环里算，另外两点只记"相对第一个点的偏移"，相位也是"第一个点的相位(先对2π取余)+偏移带来的相位差"。
#   世界坐标有几公里，直接算x和x+e两个点各自的相位再相减，高层的相位差会被float的舍入吃掉，法线全是噪点。
# 层数按像素在水面上盖多大来定(一层浪的波长至少是像素大小的Detail倍才算，材质参数Wave Normal Pixels，
#   调小更锐但远处更容易闪)，近处36层，越远越少。
# 最后照原版按距离把法线往竖直方向收(最多收80%)。
# 输入：WP绝对世界坐标 Rel相对相机的世界坐标(求像素大小和距离用，绝对坐标的精度不够) Amp浪幅系数 T时间 A浪幅(厘米) Detail见上
#   Side正面1背面-1 BackOct背面的层数上限
# ---------------------------------------------------------------------------------------------
def pixel_normal_code():
    return ("const float S = %s; const float DRAG = %s; const float ANGLE = %s; const float FW = %s; const float GAIN = %s;\n"
            % (wave_const("WAVE_SCALE"), wave_const("DRAG_MULT"), wave_const("ITER_ANGLE"), wave_const("FULL_WEIGHT"), wave_const("OUTPUT_GAIN"))
            + "const float ES = 0.01;\n"       # 差分步长(波浪空间)，和原版一样
              "const float TWO_PI = 6.2831853;\n"
              "float fa = length(ddx(Rel.xy)); float fb = length(ddy(Rel.xy));\n"
              # 像素在水面上是个长条(掠射角时视线方向很长)：按长边算远处全是平的，按短边算贴着水线全是噪点，取偏向长边的折中。
              "float foot = max(pow(max(fa, fb), 0.75) * pow(max(min(fa, fb), 0.0001), 0.25), 0.001);\n"
              # 背面(从水下往上看)的层数另有上限(材质参数Underside Normal Octaves，默认12)：透过水面看到的东西是按法线偏折采样的，
              # 层数太多画面全是噪点。背面的细碎扰动主要靠纹理浪(Underside Detail Normal Strength)。
              "float n = clamp(log(TWO_PI / S / (max(Detail, 1.0) * foot)) / log(1.18) + 1.0, 0.0, Side < 0.0 ? clamp(BackOct, 0.0, 36.0) : 36.0);\n"
              "float px = WP.x * S; float py = WP.y * S;\n"
              "float len = max(sqrt(px * px + py * py), 0.0001);\n"
              "float ph = len * 0.1;\n"
              "float phx = 0.1 * ES * px / len; float phy = 0.1 * ES * py / len;\n"
              "float ax = ES; float ay = 0.0; float bx = 0.0; float by = ES;\n"
              "float iter = 0.0; float f = 1.0; float tm = 2.0; float w = 1.0;\n"
              "float sx = 0.0; float sy = 0.0;\n"
              "float count = ceil(n);\n"
              "for (int i = 0; i < 36; i++) {\n"
              " if (float(i) >= count) break;\n"
              " float k = min(n - float(i), 1.0);\n"
              " float dirx = sin(iter); float diry = cos(iter);\n"
              " float x0 = fmod((dirx * px + diry * py) * f + T * tm + ph, TWO_PI);\n"
              " float x1 = x0 + (dirx * ax + diry * ay) * f + phx;\n"
              " float x2 = x0 + (dirx * bx + diry * by) * f + phy;\n"
              " float w0 = exp(sin(x0) - 1.0); float d0 = w0 * cos(x0);\n"
              " float w1 = exp(sin(x1) - 1.0); float d1 = w1 * cos(x1);\n"
              " float w2 = exp(sin(x2) - 1.0); float d2 = w2 * cos(x2);\n"
              " float we = w * k;\n"
              " float drag = we * DRAG;\n"
              " px -= dirx * d0 * drag; py -= diry * d0 * drag;\n"
              " ax -= dirx * (d1 - d0) * drag; ay -= diry * (d1 - d0) * drag;\n"
              " bx -= dirx * (d2 - d0) * drag; by -= diry * (d2 - d0) * drag;\n"
              " sx += (w1 - w0) * we; sy += (w2 - w0) * we;\n"
              " w *= 0.8; f *= 1.18; tm *= 1.07; iter += ANGLE;\n"
              "}\n"
              "float slope = Amp * A * GAIN / FW * S / ES;\n"
              "float3 nrm = normalize(float3(-sx * slope, -sy * slope, 1.0));\n"
              "float flatten = 0.8 * min(1.0, sqrt(length(Rel.xyz) * S * 0.01) * 1.1);\n"
              "return normalize(lerp(nrm, float3(0.0, 0.0, 1.0), flatten));")


def wave_block(x_expr, y_expr, t_expr, it_expr, out_var):
    _block_counter[0] += 1
    n = _block_counter[0]
    xv, yv, tv, iv = "wx%d" % n, "wy%d" % n, "wt%d" % n, "wi%d" % n
    body = re.sub(r"\bx\b", xv, WAVE_BODY)
    body = re.sub(r"\by\b", yv, body)
    body = re.sub(r"\bt\b", tv, body)
    body = re.sub(r"\biterations\b", iv, body)
    # 最后一个return换成赋值
    idx = body.rindex("return ")
    end = body.index(";", idx)
    body = body[:idx] + out_var + " = " + body[idx + len("return "):end] + ";" + body[end + 1:]
    return "{\n float %s = %s; float %s = %s; float %s = %s; float %s = %s;\n%s\n}\n" % (
        xv, x_expr, yv, y_expr, tv, t_expr, iv, it_expr, body)


# ---------------------------------------------------------------------------------------------
# 资产工具
# ---------------------------------------------------------------------------------------------
def get_or_create(name, asset_class, factory):
    path = "%s/%s" % (PACKAGE_DIR, name)
    asset = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if asset is None:
        asset = asset_tools.create_asset(name, PACKAGE_DIR, asset_class, factory)
    return asset


def set_prop(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as e:  # noqa
        fail("cannot set %s.%s: %s" % (obj.get_name(), name, str(e)[:150]))
        return False


def clear_graph(mat):
    # delete_all_material_expressions一次删不干净，重复到清空为止，免得重跑时留下一堆孤立节点。
    for _ in range(10):
        if mel.get_num_material_expressions(mat) == 0:
            return
        mel.delete_all_material_expressions(mat)
    if mel.get_num_material_expressions(mat) != 0:
        fail("could not clear %s" % mat.get_name())


def add_expr(mat, cls, x, y):
    return mel.create_material_expression(mat, cls, x, y)


def connect(src, src_out, dst, dst_in):
    if not mel.connect_material_expressions(src, src_out, dst, dst_in):
        fail("connect failed: %s.%s -> %s.%s" % (src.get_name(), src_out, dst.get_name(), dst_in))


def make_custom(mat, name, code, inputs, output_type, x, y):
    node = add_expr(mat, unreal.MaterialExpressionCustom, x, y)
    set_prop(node, "description", name)
    set_prop(node, "code", code)
    set_prop(node, "output_type", output_type)
    items = []
    for in_name in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", in_name)
        items.append(ci)
    set_prop(node, "inputs", items)
    return node


def collection_param(mat, mpc, param, x, y):
    node = add_expr(mat, unreal.MaterialExpressionCollectionParameter, x, y)
    set_prop(node, "collection", mpc)
    set_prop(node, "parameter_name", param)
    return node


def vector_param(mat, name, rgb, x, y):
    node = add_expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    set_prop(node, "parameter_name", name)
    set_prop(node, "default_value", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return node


def scalar_param(mat, name, value, x, y):
    node = add_expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    set_prop(node, "parameter_name", name)
    set_prop(node, "default_value", value)
    return node


def recompile_and_save(mat, path):
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    warn("saved %s" % path)


# ---------------------------------------------------------------------------------------------
# MPC_Water
# ---------------------------------------------------------------------------------------------
MPC_SCALARS = [
    "WaterTime",       # 世界时间(秒)
    "WaterBaseLevel",  # 相机所在格的水位(厘米，平的，不含角点插值)；所在格没水时是-1e9。水花粒子材质M_WaterSplash用
    "WaveAmplitude",   # 浪幅(厘米)
    "WaterRain",       # 现在下雨的强度(0~1)，水面上的雨点涟漪用；天气组件经水面组件的 SetRain 给
]
MPC_VECTORS = [
    "WaterCornerLevels",      # 相机所在地形格4个角的基准水位(厘米)：x=(cx,cy) y=(cx+1,cy) z=(cx,cy+1) w=(cx+1,cy+1)
    "WaterCornerAmplitudes",  # 同上4个角的浪幅(厘米，已乘WaveAmplitude)
    "WaterCell",              # xy=相机所在地形格的原点(厘米) z=相机处水面网格的格距(厘米) w=那里画的浪的层数
    "WaterState",             # x=0相机在水上/不在水里 1近裁切面整个在水下 2水面穿过近裁切面  y=相机处的基准水位  z=调试显示
    "WaterLight",             # 不走大气的补光(天空组件的环境光)落到水面的照度(带颜色，lux)；太阳/月光/天光由材质直接读引擎的值
    "WaterScatter",           # 水体散射的颜色(反照率)
    "WaterAbsorption",        # 每厘米的吸收(RGB)
    "WaterFog",               # x=每厘米的雾浓度 y=相机每深1厘米亮度的衰减 z=朝上看/朝下看的明暗差
    # 水面交互波纹(UForeverRippleFrameworkComponent)：四级状态贴图，第n级盖的边长是第0级的2^n倍。
    "WaterRipple",            # x=第0级覆盖的边长(厘米) y=每级边上的像素数 z=在不在算(0=现在没有波纹，材质里整个跳过) w=不用
    "WaterRippleCenter0",     # xy=第0~3级窗口中心的世界坐标(厘米)，z=这一级在不在算。各级在自己的窗口边上淡出
    "WaterRippleCenter1",
    "WaterRippleCenter2",
    "WaterRippleCenter3",
]


def build_mpc():
    mpc = get_or_create("MPC_Water", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    # 材质是按参数的内部编号(GUID)引用参数集里的参数的，不是按名字：已有的参数必须原样留着(连同编号)，只追加新的、去掉不要的。
    # 整个列表重建会让所有引用它的材质(包括本脚本管不到的，比如水花粒子的M_WaterSplash)报"CollectionParameter has invalid parameter"。
    old_scalars = {str(p.get_editor_property("parameter_name")): p for p in mpc.get_editor_property("scalar_parameters")}
    scalars = []
    for pname in MPC_SCALARS:
        p = old_scalars.get(pname)
        if p is None:
            p = unreal.CollectionScalarParameter()  # 新建的结构自带一个新编号
            p.set_editor_property("parameter_name", pname)
            p.set_editor_property("default_value", 0.0)
        scalars.append(p)
    set_prop(mpc, "scalar_parameters", scalars)
    old_vectors = {str(p.get_editor_property("parameter_name")): p for p in mpc.get_editor_property("vector_parameters")}
    vectors = []
    for pname in MPC_VECTORS:
        p = old_vectors.get(pname)
        if p is None:
            p = unreal.CollectionVectorParameter()
            p.set_editor_property("parameter_name", pname)
            p.set_editor_property("default_value", unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
        vectors.append(p)
    set_prop(mpc, "vector_parameters", vectors)
    unreal.EditorAssetLibrary.save_asset("%s/MPC_Water" % PACKAGE_DIR)
    warn("saved MPC_Water")
    return mpc


# ---------------------------------------------------------------------------------------------
# 水面交互波纹(Source/Forever/Framework/ForeverRippleFrameworkComponent)
#   状态图集(C++ 运行时建两张，来回写)：2x2 个格子，一格一级(R=高度厘米 G=速度厘米/秒，B 不用)，每级自己按世界坐标回绕。
#   M_WaterRippleStep    推进一步：整张图集画一遍，读上一张、写下一张；四级的参数各给各的，按像素在哪个格子里挑
#   M_WaterRippleStamp   往状态里加一个扰动(加法混合)，C++ 在画布上按三角形画，每个扰动的参数放在顶点色的 4 个字节里
# 第 n 级盖的边长是第 0 级的 2^n 倍，各级用自己的波速各算各的，水面材质把四级加起来(不是选最细的一级)。
# 水面材质通过贴图参数 RippleAtlas 读"最新的那一张"，水面组件给水面网格用的材质实例每帧换(默认是一张黑图=没有波纹)。
# 开销主要在渲染线程：往一张贴图里画一块有约 0.15 毫秒的固定开销。所以四级挤在一张图集里、共用一个材质、每帧只算一步
# (2026-12-23 实测：每级两张贴图各画三次=12 块时多 2.3 毫秒；合成图集、每级一块、每帧两步=9 块时多 1.5 毫秒)。
# ---------------------------------------------------------------------------------------------
RIPPLE_LEVELS = 4
RIPPLE_PIXELS = 1024     # 一级边上的像素数；图集是它的两倍
RIPPLE_STAMP_MAX = 8.0   # 一个扰动一帧最多把水面推高多少厘米(顶点色里按开方编码)，C++ 里同名常量 kStampMax

# 输入：UV=图集坐标 Prev=上一张图集 Common=(1/一级的像素数, 扩散系数, 窗口边上的阻尼)
#       Step0..3=各级的(波速²×时间步/像素大小², 速度留多少, 高度留多少, 这一级在不在算)
#       Edge0..3=各级的(窗口中心在这一级里的贴图坐标 xy, 不用, 时间步(秒))
# 波动方程的显式差分：速度 += 系数×(上下左右的高度和 - 4×自己)；高度 += 速度×时间步。相邻像素按这一级自己的格子回绕。
# 另加一点扩散(高度往周围平均一点)：只有一两个像素宽的锯齿波传得比正常的波慢，留在原地越攒越多，成了一片麻点，靠它抹掉。
# 窗口最外面一圈把波吸掉：波传到边上不会从格子另一头绕回来。没在算的级整格写 0。
RIPPLE_STEP_CODE = """
struct FRippleStepFn
{
	float3 Tap(Texture2D map, SamplerState ss, float2 tile, float2 local)
	{
		return Texture2DSampleLevel(map, ss, (tile + frac(local)) * 0.5, 0).rgb;
	}
};
FRippleStepFn Fn;
float2 tile = step(0.5, UV);
float level = tile.x + tile.y * 2.0;
float4 S = level < 0.5 ? Step0 : (level < 1.5 ? Step1 : (level < 2.5 ? Step2 : Step3));
float4 E = level < 0.5 ? Edge0 : (level < 1.5 ? Edge1 : (level < 2.5 ? Edge2 : Edge3));
if (S.w < 0.5) return float3(0.0, 0.0, 0.0);
float2 local = UV * 2.0 - tile;
float px = Common.x;
float3 c = Fn.Tap(Prev, PrevSampler, tile, local);
float3 l = Fn.Tap(Prev, PrevSampler, tile, local + float2(-px, 0.0));
float3 r = Fn.Tap(Prev, PrevSampler, tile, local + float2(px, 0.0));
float3 u = Fn.Tap(Prev, PrevSampler, tile, local + float2(0.0, -px));
float3 d = Fn.Tap(Prev, PrevSampler, tile, local + float2(0.0, px));
float lap = l.r + r.r + u.r + d.r - 4.0 * c.r;
float v = (c.g + S.x * lap) * S.y;
float h = (c.r + v * E.w + Common.y * lap) * S.z;
float2 fromCenter = abs(frac(local - E.xy + 0.5) - 0.5) * 2.0;
float keep = 1.0 - saturate((max(fromCenter.x, fromCenter.y) - 0.80) / 0.18) * Common.z;
return float3(clamp(h * keep, -40.0, 40.0), clamp(v * keep, -3000.0, 3000.0), 0.0);
"""

# 输入：UV=扰动的局部坐标 + 2×(这一级在图集里的格子)：小数部分 u 沿物体的前进方向(0 是后、1 是前)、v 是横向
#       Color=顶点色：r=轮廓的软边占半径的比例 g=移动的强度 b=不用 a=砸水的强度   TilePixels=一级的像素数  MaxHeight=RIPPLE_STAMP_MAX
# 轮廓是个椭圆(四边形的长宽比决定)。移动：软边那一圈前面推高、后面拉低(物体往前挪一帧，水面跟着挪的那一点差)；
# 砸水：软边那一圈整个推高。强度按开方编码(小的扰动也有足够的精度)，解出来的单位是厘米。
# 画到自己那一级的格子外面的部分不要：扰动跨过格子边时 C++ 会在另一头再画一份，这一份伸进别的级的格子里的部分得丢掉。
RIPPLE_STAMP_CODE = """
float2 tile = floor(UV * 0.5 + 1.0e-4);
float2 pixelTile = floor(Parameters.SvPosition.xy / TilePixels);
if (pixelTile.x != tile.x || pixelTile.y != tile.y) return float3(0.0, 0.0, 0.0);
float2 p = (UV - tile * 2.0) * 2.0 - 1.0;
float radius = length(p);
float soft = max(Color.r, 0.02);
float t = saturate((radius - (1.0 - soft)) / soft);
float band = 4.0 * t * (1.0 - t) * step(radius, 1.0);
float motion = Color.g * Color.g * MaxHeight;
float impact = Color.a * Color.a * MaxHeight;
float lift = band * (motion * p.x / max(radius, 1.0e-3) + impact);
return float3(lift, 0.0, 0.0);
"""


def vector4_param(mat, name, x, y):
    # 向量参数默认输出只有 RGB，要 4 个分量得把 A 接上。
    node = add_expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    set_prop(node, "parameter_name", name)
    set_prop(node, "default_value", unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
    both = add_expr(mat, unreal.MaterialExpressionAppendVector, x + 200, y)
    connect(node, "", both, "A")
    connect(node, "A", both, "B")
    return both


def fresh_material(name):
    path = "%s/%s" % (PACKAGE_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if not unreal.EditorAssetLibrary.delete_asset(path):
            fail("cannot delete old %s" % path)
    return asset_tools.create_asset(name, PACKAGE_DIR, unreal.Material, unreal.MaterialFactoryNew())


def build_ripple():
    # 早先的做法留下的贴图资产(每级一张、再后来一张图集)：状态图集现在由 C++ 运行时建，不是资产了。
    for name in ["RT_WaterRipple"] + ["RT_WaterRipple%d" % level for level in range(RIPPLE_LEVELS)]:
        old = "%s/%s" % (PACKAGE_DIR, name)
        if unreal.EditorAssetLibrary.does_asset_exist(old):
            unreal.EditorAssetLibrary.delete_asset(old)
    black = unreal.EditorAssetLibrary.load_asset(BLACK_TEXTURE)
    if black is None:
        fail("cannot load %s" % BLACK_TEXTURE)
        return False

    # 推进一步。不受光、不透明，自发光就是写进贴图的数；高度和速度有正有负，要打开"允许负的自发光"。
    step = fresh_material("M_WaterRippleStep")
    set_prop(step, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    set_prop(step, "allow_negative_emissive_color", True)
    uv = add_expr(step, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    prev = add_expr(step, unreal.MaterialExpressionTextureObjectParameter, -900, 120)
    set_prop(prev, "parameter_name", "Prev")
    set_prop(prev, "texture", black)
    # 取样类型得和默认贴图(引擎的黑图，按颜色存的)一致，不然材质编译报错；Custom 节点里是自己取样的，运行时换成浮点图集照常读。
    set_prop(prev, "sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    names = ["Common"] + ["Step%d" % level for level in range(RIPPLE_LEVELS)] + ["Edge%d" % level for level in range(RIPPLE_LEVELS)]
    step_node = make_custom(step, "RippleStep", RIPPLE_STEP_CODE, ["UV", "Prev"] + names, unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0)
    connect(uv, "", step_node, "UV")
    connect(prev, "", step_node, "Prev")
    for index, name in enumerate(names):
        connect(vector4_param(step, name, -900, 260 + index * 160), "", step_node, name)
    mel.connect_material_property(step_node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    recompile_and_save(step, "%s/M_WaterRippleStep" % PACKAGE_DIR)

    # 加一个扰动：加法混合，参数走顶点色。
    stamp = fresh_material("M_WaterRippleStamp")
    set_prop(stamp, "blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    set_prop(stamp, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    set_prop(stamp, "allow_negative_emissive_color", True)
    stamp_uv = add_expr(stamp, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    color = add_expr(stamp, unreal.MaterialExpressionVertexColor, -900, 120)
    color4 = add_expr(stamp, unreal.MaterialExpressionAppendVector, -700, 120)
    connect(color, "", color4, "A")
    connect(color, "A", color4, "B")
    tile_pixels = add_expr(stamp, unreal.MaterialExpressionConstant, -900, 300)
    set_prop(tile_pixels, "r", float(RIPPLE_PIXELS))
    max_height = add_expr(stamp, unreal.MaterialExpressionConstant, -900, 380)
    set_prop(max_height, "r", RIPPLE_STAMP_MAX)
    stamp_node = make_custom(stamp, "RippleStamp", RIPPLE_STAMP_CODE, ["UV", "Color", "TilePixels", "MaxHeight"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0)
    connect(stamp_uv, "", stamp_node, "UV")
    connect(color4, "", stamp_node, "Color")
    connect(tile_pixels, "", stamp_node, "TilePixels")
    connect(max_height, "", stamp_node, "MaxHeight")
    mel.connect_material_property(stamp_node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    recompile_and_save(stamp, "%s/M_WaterRippleStamp" % PACKAGE_DIR)
    return True


# 水面材质里读波纹：四级各取高度差算斜率，各级在自己的窗口边上淡出，加起来。返回 xy=法线的偏移(和雨点涟漪同一个含义，乘过 Strength)，zw=没放大的坡度(提亮用)。
# 输入：WP=像素的世界坐标 Info=MPC_Water.WaterRipple C0..C3=各级窗口中心(z=这一级在不在算) Atlas=状态图集
#       (贴图参数 RippleAtlas，水面组件每帧换成最新的那张；默认是黑图) Strength=材质参数 Ripple Normal Strength
# 交互波纹在水面上改法线，外加一点"坡度越陡越发白"的提亮(材质参数 Ripple Lift Strength，1=第一版的量；第一版尾迹是两道白线，
# 用户说像画上去的，先整个去掉，后来要回四分之一看效果，2026-12-23)。不画白沫(花纹太丑，用户让删的)、不挪顶点。
INTERACT_CODE = """
struct FWaterInteractFn
{
	// 一级的贡献：水面的斜率(厘米/厘米)，已乘窗口边上的淡出。tile=这一级在图集里的格子。
	// 取样点夹在自己的格子里(离格子边至少半个像素)：双线性不会混进旁边格子里别的级。
	// 这一级没在算、或者这个像素在它的窗口外面时整个跳过(真的分支，不取样)：屏幕上大部分水面离相机远，四级都不在范围里。
	float2 Level(Texture2D map, SamplerState ss, float2 wp, float3 center, float2 tile, float size, float px)
	{
		float2 result = float2(0.0, 0.0);
		// 离窗口中心多远(1=窗口边)。这里不能取小数部分：贴图是回绕的，窗口以外的水面会取到绕回来的内容，远处就冒出重复的波纹。
		float2 fromCenter = abs(wp - center.xy) / size * 2.0;
		float weight = (1.0 - smoothstep(0.66, 0.82, max(fromCenter.x, fromCenter.y))) * step(0.5, center.z);
		[branch]
		if (weight > 0.0)
		{
			float2 uv = wp / size;
			float low = 0.5 * px;
			float high = 1.0 - 0.5 * px;
			float here = map.SampleLevel(ss, (tile + clamp(frac(uv), low, high)) * 0.5, 0).r;
			float aheadX = map.SampleLevel(ss, (tile + clamp(frac(uv + float2(px, 0.0)), low, high)) * 0.5, 0).r;
			float aheadY = map.SampleLevel(ss, (tile + clamp(frac(uv + float2(0.0, px)), low, high)) * 0.5, 0).r;
			result = float2(aheadX - here, aheadY - here) / (size * px) * weight;
		}
		return result;
	}
};
FWaterInteractFn Fn;
float2 slope = float2(0.0, 0.0);
float2 raw = float2(0.0, 0.0);
// 没有波纹在算时整段跳过。必须是真的分支：编译器要是把它摊平，水面每个像素每帧都白白取十几次样(2026-12-23 实测睡着之后水面那一步仍多 0.2 毫秒)。
[branch]
if (Info.z > 0.5)
{
	float px = 1.0 / Info.y;
	// 四级相加：每级管自己那一段波长。
	slope = Fn.Level(Atlas, AtlasSampler, WP.xy, C0.xyz, float2(0.0, 0.0), Info.x, px)
		+ Fn.Level(Atlas, AtlasSampler, WP.xy, C1.xyz, float2(1.0, 0.0), Info.x * 2.0, px)
		+ Fn.Level(Atlas, AtlasSampler, WP.xy, C2.xyz, float2(0.0, 1.0), Info.x * 4.0, px)
		+ Fn.Level(Atlas, AtlasSampler, WP.xy, C3.xyz, float2(1.0, 1.0), Info.x * 8.0, px);
	// 提亮按没放大的坡度算(只把太陡的夹一下)，和第一版同一个量纲。
	raw = slope * min(1.0, 0.7 / max(length(slope), 1.0e-4));
	// 法线用放大过的。斜率太陡的夹一下(砸得很重的那一瞬间)，不然反射整个翻过去是一块黑。
	slope *= Strength;
	float steep = length(slope);
	slope *= min(1.0, 0.7 / max(steep, 1.0e-4));
}
return float4(-slope, -raw);
"""
BLACK_TEXTURE = "/Engine/EngineResources/Black"


# ---------------------------------------------------------------------------------------------
# MF_WaterSurface
# ---------------------------------------------------------------------------------------------
def function_input(func, name, input_type, priority, x, y, default=None):
    node = mel.create_material_expression_in_function(func, unreal.MaterialExpressionFunctionInput, x, y)
    set_prop(node, "input_name", name)
    set_prop(node, "input_type", input_type)
    set_prop(node, "sort_priority", priority)
    if default is not None:
        set_prop(node, "use_preview_value_as_default", True)
        # 默认值：接一个常量到Preview输入(preview_value是FVector4f，Python里没法赋值)
        constant = mel.create_material_expression_in_function(func, unreal.MaterialExpressionConstant, x - 200, y)
        set_prop(constant, "r", default[0])
        connect(constant, "", node, "Preview")
    return node


def function_output(func, name, priority, x, y):
    node = mel.create_material_expression_in_function(func, unreal.MaterialExpressionFunctionOutput, x, y)
    set_prop(node, "output_name", name)
    set_prop(node, "sort_priority", priority)
    return node


def build_function(mpc):
    func = get_or_create("MF_WaterSurface", unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    for _ in range(10):
        if mel.get_num_material_expressions_in_function(func) == 0:
            break
        mel.delete_all_material_expressions_in_function(func)
    set_prop(func, "description", "Water surface wave: Height (cm), Offset (0,0,Height) and Normal at a world position. "
                                  "AmplitudeFactor 0..1 scales MPC_Water.WaveAmplitude; Octaves = number of wave octaves (0..12).")
    set_prop(func, "expose_to_library", True)

    wp = function_input(func, "WorldPosition", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3, 0, -1200, 0)
    amp = function_input(func, "AmplitudeFactor", unreal.FunctionInputType.FUNCTION_INPUT_SCALAR, 1, -1200, 200, (1.0, 0.0, 0.0, 0.0))
    octv = function_input(func, "Octaves", unreal.FunctionInputType.FUNCTION_INPUT_SCALAR, 2, -1200, 400, (12.0, 0.0, 0.0, 0.0))
    time_node = mel.create_material_expression_in_function(func, unreal.MaterialExpressionCollectionParameter, -1200, 600)
    set_prop(time_node, "collection", mpc)
    set_prop(time_node, "parameter_name", "WaterTime")
    amp_node = mel.create_material_expression_in_function(func, unreal.MaterialExpressionCollectionParameter, -1200, 760)
    set_prop(amp_node, "collection", mpc)
    set_prop(amp_node, "parameter_name", "WaveAmplitude")

    # xyz=法线(把同一个高度表达式在(x,y)、(x+e,y)、(x,y+e)求值做差分)，w=高度(厘米)。
    code = ("float e = 20.0;\n"
            "float h0; float hx; float hy;\n"
            + wave_block("WP.x", "WP.y", "T", "Oct", "h0")
            + wave_block("WP.x + e", "WP.y", "T", "Oct", "hx")
            + wave_block("WP.x", "WP.y + e", "T", "Oct", "hy")
            + "float s = Amp * A;\n"
              "float3 nrm = normalize(float3(-(hx - h0) * s, -(hy - h0) * s, e));\n"
              "return float4(nrm, h0 * s);")
    node = mel.create_material_expression_in_function(func, unreal.MaterialExpressionCustom, -800, 200)
    set_prop(node, "description", "WaterWave")
    set_prop(node, "code", code)
    set_prop(node, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    items = []
    for in_name in ["WP", "Amp", "Oct", "T", "A"]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", in_name)
        items.append(ci)
    set_prop(node, "inputs", items)
    connect(wp, "", node, "WP")
    connect(amp, "", node, "Amp")
    connect(octv, "", node, "Oct")
    connect(time_node, "", node, "T")
    connect(amp_node, "", node, "A")

    height = mel.create_material_expression_in_function(func, unreal.MaterialExpressionComponentMask, -400, 0)
    for ch, on in (("r", False), ("g", False), ("b", False), ("a", True)):
        set_prop(height, ch, on)
    connect(node, "", height, "")
    normal = mel.create_material_expression_in_function(func, unreal.MaterialExpressionComponentMask, -400, 400)
    for ch, on in (("r", True), ("g", True), ("b", True), ("a", False)):
        set_prop(normal, ch, on)
    connect(node, "", normal, "")
    zero2 = mel.create_material_expression_in_function(func, unreal.MaterialExpressionConstant2Vector, -400, 200)
    set_prop(zero2, "r", 0.0)
    set_prop(zero2, "g", 0.0)
    offset = mel.create_material_expression_in_function(func, unreal.MaterialExpressionAppendVector, -200, 200)
    connect(zero2, "", offset, "A")
    connect(height, "", offset, "B")

    connect(height, "", function_output(func, "Height", 0, 0, 0), "")
    connect(offset, "", function_output(func, "Offset", 1, 0, 200), "")
    connect(normal, "", function_output(func, "Normal", 2, 0, 400), "")
    mel.update_material_function(func, None)
    unreal.EditorAssetLibrary.save_asset("%s/MF_WaterSurface" % PACKAGE_DIR)
    warn("saved MF_WaterSurface")
    return func


# ---------------------------------------------------------------------------------------------
# 落到水面的光(水下后处理和水面背面共用)：算出"被这些光照着的白色漫反射面的亮度"(=照度/π)，水体散射的亮度=散射颜色×它。
# 直接读引擎这一帧的值，和场景里别的物体受的光严格一致，昼夜、月光、天气、黄昏都自己跟着变：
#   直射光=0号大气光(白天是太阳，夜里是扮月光的同一盏灯)到地面的照度(已含大气透射率)×高度角正弦；
#   天光=实时捕获的天光球谐在"朝上"方向的漫反射值×天光颜色；
#   Light输入=不走大气的补光(天空组件那盏不投影的环境光)的照度，由C++经MPC_Water.WaterLight给。
# ---------------------------------------------------------------------------------------------
def light_block(out_var):
    return ("float3 " + out_var + ";\n"
            "{\n"
            # Light.a = 太阳没被云挡住的比例(天空组件 GetAmbientIlluminance 给，晴天 1)：引擎的云影只作用在正常受光的表面上，这里读到的照度没被云挡。
            " float3 direct = ResolvedView.AtmosphereLightIlluminanceOnGroundPostTransmittance[0].rgb * max(ResolvedView.AtmosphereLightDirection[0].z, 0.0) * Light.a;\n"
            " float4 up4 = float4(0.0, 0.0, 1.0, 1.0);\n"
            " float3 sh = float3(dot(View.SkyIrradianceEnvironmentMap[0], up4), dot(View.SkyIrradianceEnvironmentMap[1], up4), dot(View.SkyIrradianceEnvironmentMap[2], up4));\n"
            " sh += float3(View.SkyIrradianceEnvironmentMap[3].z, View.SkyIrradianceEnvironmentMap[4].z, View.SkyIrradianceEnvironmentMap[5].z);\n"
            " " + out_var + " = (direct + Light.rgb) / 3.14159265 + max(sh, 0.0) * ResolvedView.SkyLightColor.rgb;\n"
            "}\n")


# ---------------------------------------------------------------------------------------------
# M_WaterSurface / MI_WaterSurface
# ---------------------------------------------------------------------------------------------
PLUGIN_MATERIAL = "/Water/Materials/WaterSurface/Water_Material"
PLUGIN_INSTANCE = "/Water/Materials/WaterSurface/Water_Material_CustomMesh"
# 雨点打在水面上的涟漪用天气那边的涟漪贴图 T_WeatherRipple(Tools/Internal/Weather/build_weather_assets.py 生成，要先跑它)。
# 缺了就不加涟漪，只报一行警告。雨的强度走 MPC_Water 的 WaterRain：一个材质最多引用两个参数集，插件的水材质自己已经用了一个，
# 加上 MPC_Water 就满了，不能再直接读天气的 MPC_Weather，由天气组件转告水面组件、水面组件写进 MPC_Water。
WEATHER_RIPPLE = "/Game/Asset/Core/Effects/Weather/Texture/T_WeatherRipple"

# 和地面水坑里的涟漪同一个算法(Tools/Internal/Weather/weather_ground.hlsl 第 6 节)：六层不同大小、朝向和节奏的圈，雨越大层数越多。
# 贴图：R=1-到落点距离/半径，GB=从落点指向外的方向，A=时间相位。返回法线的 xy 偏移。
RIPPLE_CODE = """
struct FWaterRippleFn
{
	float2 Rot(float2 v, float c, float s) { return float2(v.x * c - v.y * s, v.x * s + v.y * c); }
	// 每个落点每一轮随机决定打不打、打多重(weight 越大打的越多)，同一个位置不会一轮接一轮规律地冒圈。
	float Ring(float4 rp, float time, float weight)
	{
		float t = rp.a + time;
		float cycle = floor(t);
		float dropFrac = t - cycle;
		float gate = frac(sin(cycle * 12.9898 + floor(rp.a * 32.0) * 4.1414) * 43758.5453);
		float hit = step(gate, lerp(0.2, 0.8, weight)) * lerp(0.55, 1.0, frac(gate * 7.31));
		float timeFrac = dropFrac - 1.0 + rp.r;
		float dropFactor = saturate(0.2 + weight * 0.8 - dropFrac);
		return hit * dropFactor * rp.r * sin(clamp(timeFrac * 9.0, 0.0, 3.0) * 3.14159265) * step(0.001, weight);
	}
};
FWaterRippleFn Fn;
// 六层：平铺尺寸(厘米)、朝向(cos, sin)、偏移、节奏、雨多大才出现。大小和朝向都不成整数比，叠起来看不出格子。
const float kTile[6] = { 160.0, 128.0, 205.0, 113.0, 263.0, 91.0 };
const float2 kTurn[6] = { float2(1.0, 0.0), float2(0.6, 0.8), float2(0.6, -0.8), float2(0.3846, 0.9231), float2(-0.5446, 0.8387), float2(-0.9063, 0.4226) };
const float kShift[6] = { 0.0, 0.31, 0.57, 0.83, 0.19, 0.43 };
const float kSpeed[6] = { 1.6, 1.85, 1.35, 2.35, 1.15, 2.1 };
const float kFrom[6] = { 0.0, 0.15, 0.3, 0.05, 0.45, 0.6 };
float2 gx = ddx(Rel.xy);
float2 gy = ddy(Rel.xy);
float dist = length(Rel.xyz);
float2 ripple = float2(0.0, 0.0);
if (Rain > 0.01 && dist < 6000.0)
{
	for (int layer = 0; layer < 6; layer++)
	{
		float c = kTurn[layer].x;
		float s = kTurn[layer].y;
		float4 rp = Texture2DSampleGrad(Ripple, RippleSampler, Fn.Rot(WP.xy, c, s) / kTile[layer] + kShift[layer],
			Fn.Rot(gx, c, s) / kTile[layer], Fn.Rot(gy, c, s) / kTile[layer]);
		float ring = Fn.Ring(rp, Time * kSpeed[layer] + kShift[layer], saturate((Rain - kFrom[layer]) * 3.0));
		ripple += Fn.Rot(rp.gb * 2.0 - 1.0, c, -s) * ring;
	}
	ripple *= 0.5 * saturate(1.0 - dist / 6000.0);
}
return float3(ripple, 0.0);
"""


def fresh_copy(src, name):
    path = "%s/%s" % (PACKAGE_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if not unreal.EditorAssetLibrary.delete_asset(path):
            fail("cannot delete old %s" % path)
    asset = unreal.EditorAssetLibrary.duplicate_asset(src, path)
    if asset is None:
        fail("cannot duplicate %s -> %s" % (src, path))
    return asset


def build_surface(mpc, func, has_ripple):
    # 先删实例再删材质(实例引用着材质)，再各复制一份。
    inst_path = "%s/MI_WaterSurface" % PACKAGE_DIR
    if unreal.EditorAssetLibrary.does_asset_exist(inst_path):
        unreal.EditorAssetLibrary.delete_asset(inst_path)
    mat = fresh_copy(PLUGIN_MATERIAL, "M_WaterSurface")
    if mat is None:
        return None

    final = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
    if final is None:
        fail("Water_Material has no material attributes input")
        return None
    final_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
    brk = add_expr(mat, unreal.MaterialExpressionBreakMaterialAttributes, 1200, 0)
    connect(final, final_out, brk, "")
    mk = add_expr(mat, unreal.MaterialExpressionMakeMaterialAttributes, 2200, 0)
    for name in mel.get_material_expression_input_names(mk):
        if name in ("WorldPositionOffset", "Normal", "EmissiveColor", "Refraction"):
            continue
        if not mel.connect_material_expressions(brk, name, mk, name):
            warn("attribute not passed through: %s" % name)

    # 我们的波浪：水面网格的顶点UV0=(浪幅系数, 层数)；别的网格(mod的泳池之类)关掉开关，用材质参数。
    world_pos = add_expr(mat, unreal.MaterialExpressionWorldPosition, 1200, 900)
    set_prop(world_pos, "world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    uv0 = add_expr(mat, unreal.MaterialExpressionTextureCoordinate, 1000, 1100)
    set_prop(uv0, "coordinate_index", 0)
    use_vertex = add_expr(mat, unreal.MaterialExpressionStaticSwitchParameter, 1400, 1100)
    set_prop(use_vertex, "parameter_name", "Wave From Vertex Data")
    set_prop(use_vertex, "default_value", True)
    set_prop(use_vertex, "group", "Forever Wave")
    param_amp = scalar_param(mat, "Wave Amplitude Factor", 1.0, 1000, 1260)
    set_prop(param_amp, "group", "Forever Wave")
    param_oct = scalar_param(mat, "Wave Octaves", 12.0, 1000, 1340)
    set_prop(param_oct, "group", "Forever Wave")
    param_uv = add_expr(mat, unreal.MaterialExpressionAppendVector, 1200, 1280)
    connect(param_amp, "", param_uv, "A")
    connect(param_oct, "", param_uv, "B")
    connect(uv0, "", use_vertex, "True")
    connect(param_uv, "", use_vertex, "False")
    amp_mask = add_expr(mat, unreal.MaterialExpressionComponentMask, 1600, 1060)
    for ch, on in (("r", True), ("g", False), ("b", False), ("a", False)):
        set_prop(amp_mask, ch, on)
    connect(use_vertex, "", amp_mask, "")
    oct_mask = add_expr(mat, unreal.MaterialExpressionComponentMask, 1600, 1180)
    for ch, on in (("r", False), ("g", True), ("b", False), ("a", False)):
        set_prop(oct_mask, ch, on)
    connect(use_vertex, "", oct_mask, "")

    call = add_expr(mat, unreal.MaterialExpressionMaterialFunctionCall, 1800, 900)
    call.set_material_function(func)
    connect(world_pos, "", call, "WorldPosition")
    connect(amp_mask, "", call, "AmplitudeFactor")
    connect(oct_mask, "", call, "Octaves")

    # 顶点偏移只用我们的波浪，原材质自己的偏移(纹理浪的高度通道，几厘米)丢掉：水面的形状必须只有一个来源，
    # 否则网格和后处理/C++算的水面对不上(2026-12-20试过叠加，半水面的分界差了两三厘米)。
    connect(call, "Offset", mk, "WorldPositionOffset")

    # 法线：逐像素按波浪函数算(pixel_normal_code，最多36层；水面网格没有倾斜，切线空间=世界空间)，
    # 再叠上原材质的法线贴图(纹理浪)。纹理浪的流向和波浪无关，只留一点给最细的碎波，强度是参数Detail Normal Strength。
    # 调试(水面组件的debugMode)：5=不叠纹理浪 6=纹理浪按原强度叠。
    rel_pos = add_expr(mat, unreal.MaterialExpressionWorldPosition, 1700, 600)
    set_prop(rel_pos, "world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    abs_pos = add_expr(mat, unreal.MaterialExpressionWorldPosition, 1700, 700)
    pixel_normal = make_custom(mat, "WavePixelNormal", pixel_normal_code(), ["WP", "Rel", "Amp", "T", "A", "Detail", "Side", "BackOct"],
                               unreal.CustomMaterialOutputType.CMOT_FLOAT3, 2000, 600)
    back_octaves = scalar_param(mat, "Underside Normal Octaves", 12.0, 1700, 1120)
    set_prop(back_octaves, "group", "Forever Wave")
    connect(back_octaves, "", pixel_normal, "BackOct")
    connect(add_expr(mat, unreal.MaterialExpressionTwoSidedSign, 1700, 1040), "", pixel_normal, "Side")
    normal_pixels = scalar_param(mat, "Wave Normal Pixels", 2.5, 1700, 960)
    set_prop(normal_pixels, "group", "Forever Wave")
    connect(normal_pixels, "", pixel_normal, "Detail")
    connect(abs_pos, "", pixel_normal, "WP")
    connect(rel_pos, "", pixel_normal, "Rel")
    connect(amp_mask, "", pixel_normal, "Amp")
    connect(collection_param(mat, mpc, "WaterTime", 1700, 800), "", pixel_normal, "T")
    connect(collection_param(mat, mpc, "WaveAmplitude", 1700, 880), "", pixel_normal, "A")
    detail_strength = scalar_param(mat, "Detail Normal Strength", 0.25, 1700, 300)
    set_prop(detail_strength, "group", "Forever Wave")
    blend = make_custom(mat, "BlendWaveNormal",
                        "float3 w = normalize(Wave.xyz);\n"
                        "float s = Side < 0.0 ? BackStrength : Strength;\n"
                        "if (State.z > 4.5 && State.z < 5.5) s = 0.0;\n"
                        "if (State.z > 5.5 && State.z < 6.5) s = 1.0;\n"
                        "float3 d = normalize(float3(Detail.xy * s, Detail.z));\n"
                        "float3 nn = normalize(float3(d.xy * w.z + w.xy * d.z, d.z * w.z));\n"
                        # 下雨时雨点的涟漪(Rip 的 xy)，正反两面都加：从水下往上看，水面被雨点打出的圈会扰动折射。
                        "nn = normalize(nn + float3(Rip.xy + Wake.xy, 0.0));\n"
                        # 掠射角看过去时，陡的浪会让反射方向朝下(指向水里)，反射出来是黑的。照原版的 R.y = abs(R.y)：
                        # 把反射方向翻回朝上，再反推出对应的法线(视线和反射方向的角平分线)。只处理正面，背面(水下)不动。
                        "if (Side > 0.0) {\n"
                        " float3 v = normalize(CamVec.xyz);\n"
                        " float3 r = reflect(-v, nn);\n"
                        " if (r.z < 0.0) { r.z = -r.z; nn = normalize(v + r); }\n"
                        "}\n"
                        "return nn;",
                        ["Wave", "Detail", "Strength", "State", "CamVec", "Side", "BackStrength", "Rip", "Wake"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, 2300, 400)
    ripple_tex = unreal.EditorAssetLibrary.load_asset(WEATHER_RIPPLE) if unreal.EditorAssetLibrary.does_asset_exist(WEATHER_RIPPLE) else None
    if ripple_tex:
        ripple = make_custom(mat, "RainRipple", RIPPLE_CODE, ["WP", "Rel", "Rain", "Time", "Ripple"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, 2000, 2600)
        connect(abs_pos, "", ripple, "WP")
        connect(rel_pos, "", ripple, "Rel")
        connect(collection_param(mat, mpc, "WaterRain", 1700, 2600), "", ripple, "Rain")
        connect(collection_param(mat, mpc, "WaterTime", 1700, 2680), "", ripple, "Time")
        ripple_node = add_expr(mat, unreal.MaterialExpressionTextureObject, 1700, 2760)
        set_prop(ripple_node, "texture", ripple_tex)
        set_prop(ripple_node, "sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        connect(ripple_node, "", ripple, "Ripple")
    else:
        warn("%s not found: water gets no rain ripples; run Tools/Internal/Weather/build_weather_assets.py first" % WEATHER_RIPPLE)
        ripple = add_expr(mat, unreal.MaterialExpressionConstant3Vector, 1700, 2600)
    # 交互波纹(人、船、车、子弹等碰到水面激起的，见上面的 build_ripple)：xy 加到法线上(下面 BlendWaveNormal 的 Wake)，
    # zw 按 Ripple Lift Strength 加到雨点涟漪那条"圈提亮"的路上(UndersideScatter 的 pits)。
    if has_ripple:
        wake = make_custom(mat, "InteractRipple", INTERACT_CODE, ["WP", "Info", "C0", "C1", "C2", "C3", "Atlas", "Strength"],
                           unreal.CustomMaterialOutputType.CMOT_FLOAT4, 2000, 3000)
        connect(abs_pos, "", wake, "WP")
        connect(collection_param(mat, mpc, "WaterRipple", 1700, 3000), "", wake, "Info")
        for level in range(RIPPLE_LEVELS):
            connect(collection_param(mat, mpc, "WaterRippleCenter%d" % level, 1700, 3160 + level * 80), "", wake, "C%d" % level)
        state = add_expr(mat, unreal.MaterialExpressionTextureObjectParameter, 1700, 3500)
        set_prop(state, "parameter_name", "RippleAtlas")
        set_prop(state, "group", "Forever Wave")
        set_prop(state, "texture", unreal.EditorAssetLibrary.load_asset(BLACK_TEXTURE))
        set_prop(state, "sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        connect(state, "", wake, "Atlas")
        # 波纹的法线叠多重：1=按模拟出来的坡度原样叠(基本看不见)。觉得尾迹太淡就在 MI_WaterSurface 里调大。
        ripple_strength = scalar_param(mat, "Ripple Normal Strength", 5.0, 1700, 3700)
        set_prop(ripple_strength, "group", "Forever Wave")
        connect(ripple_strength, "", wake, "Strength")
    else:
        warn("ripple materials missing: water gets no interactive ripples")
        wake = add_expr(mat, unreal.MaterialExpressionConstant4Vector, 1700, 3000)
    # 波纹陡的地方发白多少：0=不提亮(只有法线)，1=第一版的量(尾迹是两道白线)。
    ripple_lift = scalar_param(mat, "Ripple Lift Strength", 0.25, 1700, 3780)
    set_prop(ripple_lift, "group", "Forever Wave")
    connect(wake, "", blend, "Wake")
    connect(ripple, "", blend, "Rip")
    # 背面(从水下往上看)纹理浪按原强度叠：水下看水面的折射扰动主要靠它(贴图有多级缩小，不会出噪点)。
    back_strength = scalar_param(mat, "Underside Detail Normal Strength", 1.0, 1700, 380)
    set_prop(back_strength, "group", "Forever Wave")
    connect(back_strength, "", blend, "BackStrength")
    connect(add_expr(mat, unreal.MaterialExpressionCameraVectorWS, 2000, 200), "", blend, "CamVec")
    connect(add_expr(mat, unreal.MaterialExpressionTwoSidedSign, 2000, 120), "", blend, "Side")
    connect(pixel_normal, "", blend, "Wave")
    connect(brk, "Normal", blend, "Detail")
    connect(detail_strength, "", blend, "Strength")
    connect(collection_param(mat, mpc, "WaterState", 2000, 300), "", blend, "State")
    connect(blend, "", mk, "Normal")

    # 水面的背面(从水下往上看)：原材质在全反射角以外是黑的。那里实际看到的是被水面反射回来的水体，补上和水下后处理同一个算法的
    # 水体散射亮度(自发光)，后处理再按到水面的这段路径叠雾，两边连续。全反射的临界角：水的折射率1.333，cos=0.661。
    back_code = ("float3 v = normalize(CamVec.xyz);\n"       # 像素指向相机
                 "float3 nrm = normalize(Nrm.xyz);\n"
                 "float cosAngle = abs(dot(v, nrm));\n"
                 "float reflected = 1.0 - smoothstep(0.661 - 0.05, 0.661 + 0.05, cosAngle);\n"
                 "float camDepth = max(State.y - CamPos.z, 0.0);\n"
                 + light_block("lit") +
                 # 反射回来的是水面下方的水体：按反射后的方向(朝下)算明暗，v是像素指向相机，背面在相机上方时v.z<0。
                 "float3 radiance = Scatter.rgb * lit * exp(-Fog.y * camDepth) * (1.0 + Fog.z * v.z);\n"
                 # 正面：雨点涟漪的圈提亮一点。水体本身的颜色比反射亮得多，光靠涟漪的法线几乎看不出来；
                 # 实际的雨打水面，一个个小坑和溅起的水是发白的。亮度按"被天光照着的白色面"算，白天黑夜自己跟着变。
                 "float2 lifted = Rip.xy + Wake.zw * WakeLift;\n"
                 "float3 pits = length(lifted) * lit * 0.2 * saturate(Side);\n"
                 # 背面(从水下往上看)：圈的一侧提亮、另一侧压暗(像被斜着照亮的小鼓包)，亮的地方和暗的地方都看得出来；
                 # 亮度按水体自己的散射光算(和水下的雾同一套)，离得越远被水吃掉越多。
                 "pits += (length(lifted) * 1.6 + (lifted.x + lifted.y) * 1.3) * radiance * saturate(-Side);\n"
                 "return max(Base.rgb + radiance * reflected * saturate(-Side) + pits, 0.0);")
    back = make_custom(mat, "UndersideScatter", back_code, ["Base", "CamVec", "Nrm", "Side", "CamPos", "State", "Light", "Scatter", "Fog", "Rip", "Wake", "WakeLift"],
                       unreal.CustomMaterialOutputType.CMOT_FLOAT3, 2000, 1500)
    connect(brk, "EmissiveColor", back, "Base")
    connect(ripple, "", back, "Rip")
    connect(wake, "", back, "Wake")
    connect(ripple_lift, "", back, "WakeLift")
    connect(add_expr(mat, unreal.MaterialExpressionCameraVectorWS, 1700, 1500), "", back, "CamVec")
    connect(add_expr(mat, unreal.MaterialExpressionPixelNormalWS, 1700, 1580), "", back, "Nrm")
    connect(add_expr(mat, unreal.MaterialExpressionTwoSidedSign, 1700, 1660), "", back, "Side")
    connect(add_expr(mat, unreal.MaterialExpressionCameraPositionWS, 1700, 1740), "", back, "CamPos")
    y = 1820
    for in_name, param in (("State", "WaterState"), ("Light", "WaterLight"), ("Scatter", "WaterScatter"), ("Fog", "WaterFog")):
        connect(collection_param(mat, mpc, param, 1700, y), "", back, in_name)
        y += 100
    connect(back, "", mk, "EmissiveColor")
    # 背面的折射减弱：贴着水面从水下往上看时，原来的折射强度会采样到屏幕外，屏幕左右两边拉出竖条。折射率向1(不偏折)靠拢。
    back_refraction = make_custom(mat, "UndersideRefraction", "return Side < 0.0 ? lerp(1.0, Ior, saturate(Strength)) : Ior;", ["Ior", "Side", "Strength"],
                                  unreal.CustomMaterialOutputType.CMOT_FLOAT1, 2000, 2300)
    connect(brk, "Refraction", back_refraction, "Ior")
    connect(add_expr(mat, unreal.MaterialExpressionTwoSidedSign, 1700, 2300), "", back_refraction, "Side")
    # 背面折射保留多少(0=不偏折，1=原强度)：调大扰动更明显，但贴着水面看时屏幕两边的竖条也会回来。
    back_refraction_strength = scalar_param(mat, "Underside Refraction Strength", 0.3, 1700, 2380)
    set_prop(back_refraction_strength, "group", "Forever Wave")
    connect(back_refraction_strength, "", back_refraction, "Strength")
    connect(back_refraction, "", mk, "Refraction")

    mel.connect_material_property(mk, "", unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES)
    recompile_and_save(mat, "%s/M_WaterSurface" % PACKAGE_DIR)

    inst = unreal.EditorAssetLibrary.duplicate_asset(PLUGIN_INSTANCE, inst_path)
    if inst is None:
        fail("cannot duplicate %s" % PLUGIN_INSTANCE)
        return mat
    mel.set_material_instance_parent(inst, mat)
    mel.update_material_instance(inst)
    unreal.EditorAssetLibrary.save_asset(inst_path)
    warn("saved %s" % inst_path)
    return mat


# ---------------------------------------------------------------------------------------------
# PP_Underwater
# ---------------------------------------------------------------------------------------------
# 水面高度(厘米)：相机所在地形格4个角的基准水位/浪幅双线性插值(和C++ ForeverWater::SampleField同一个写法)+浪幅×波浪。
def surface_block(p_expr, out_var):
    return ("{\n"
            " float2 sp = " + p_expr + ";\n"
            " float su = (sp.x - Cell.x) / 1000.0;\n"
            " float sv = (sp.y - Cell.y) / 1000.0;\n"
            " float slo = Lvl.x + (Lvl.y - Lvl.x) * su;\n"
            " float shi = Lvl.z + (Lvl.w - Lvl.z) * su;\n"
            " float sbase = slo + (shi - slo) * sv;\n"
            " float salo = Amp.x + (Amp.y - Amp.x) * su;\n"
            " float sahi = Amp.z + (Amp.w - Amp.z) * su;\n"
            " float samp = salo + (sahi - salo) * sv;\n"
            " float sw = 0.0;\n"
            + wave_block("sp.x", "sp.y", "T", "Cell.w", "sw") +
            " " + out_var + " = sbase + samp * sw;\n"
            "}\n")


def build_underwater(mpc):
    mat = get_or_create("PP_Underwater", unreal.Material, unreal.MaterialFactoryNew())
    clear_graph(mat)

    set_prop(mat, "material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    set_prop(mat, "blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_BEFORE_BLOOM)

    scene_color = add_expr(mat, unreal.MaterialExpressionSceneTexture, -1400, 0)
    set_prop(scene_color, "scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    scene_depth = add_expr(mat, unreal.MaterialExpressionSceneTexture, -1400, 200)
    set_prop(scene_depth, "scene_texture_id", unreal.SceneTextureId.PPI_SCENE_DEPTH)
    cam_pos = add_expr(mat, unreal.MaterialExpressionCameraPositionWS, -1400, 400)

    # 视口坐标(0~1)：后处理材质里0号纹理坐标就是它，接到场景颜色/深度的UV和主节点上。
    viewport_uv = add_expr(mat, unreal.MaterialExpressionTextureCoordinate, -1700, 100)
    set_prop(viewport_uv, "coordinate_index", 0)
    connect(viewport_uv, "", scene_color, "UVs")
    connect(viewport_uv, "", scene_depth, "UVs")

    # 同一个像素取两个点：场景点(线性深度depth处)和视线在近裁切面上的起点。都由视口坐标换成屏幕坐标(-1~1，y朝上)，
    # 再乘ScreenToTranslatedWorld得到平移世界坐标；世界坐标=相机世界坐标+(它-相机的平移世界坐标)，不依赖LWC类型的PreViewTranslation。
    # 不能用像素坐标(SvPosition)配SVPositionToTranslatedWorld：这个后处理在超分辨率(TSR)放大之后跑，像素坐标是输出分辨率的，
    # 那个矩阵却是按内部渲染分辨率建的，算出来的点会偏(2026-12-20实测：内部74%时屏幕中心的起点低了2厘米，半水面的分界对不上)。
    code = ("float3 sceneColor = Color.rgb;\n"
            "float mode = State.x;\n"
            "if (mode < 0.5) return sceneColor;\n"
            "float depth = min(D.x, 5000000.0);\n"  # SceneTexture输出是float4，取R=线性场景深度(cm)
            "float2 screenPos = float2(UV.x * 2.0 - 1.0, 1.0 - UV.y * 2.0);\n"
            "float nearDepth = ResolvedView.NearPlane;\n"
            "float3 pwT = mul(float4(screenPos * depth, depth, 1.0), ResolvedView.ScreenToTranslatedWorld).xyz;\n"
            "float3 pnT = mul(float4(screenPos * nearDepth, nearDepth, 1.0), ResolvedView.ScreenToTranslatedWorld).xyz;\n"
            "float3 pw = CamPos + (pwT - ResolvedView.TranslatedWorldCameraOrigin);\n"
            "float3 pn = CamPos + (pnT - ResolvedView.TranslatedWorldCameraOrigin);\n"
            # 判据：视线起点(近裁切面上的点)在水面下才加效果。水面=水面网格光栅化出来的那个面：起点所在的网格小格按固定对角线
            # (左下-右上)分成两个三角形，取起点所在那个三角形3个顶点的水面高度做平面插值——和网格被近裁切面切出来的折线是同一条线，
            # 所以半水面时后处理的边界和网格的边缘对得上，和网格疏密无关。
            "bool startUnder = true;\n"
            "if (mode > 1.5) {\n"
            " float g = Cell.z;\n"
            " float2 q = pn.xy / g;\n"
            " float2 c0 = floor(q);\n"
            " float2 f = q - c0;\n"
            " float2 p00 = c0 * g;\n"
            " float2 p11 = p00 + float2(g, g);\n"
            " bool upper = f.y >= f.x;\n"
            " float2 pm = upper ? float2(p00.x, p11.y) : float2(p11.x, p00.y);\n"
            " float z00 = 0.0; float z11 = 0.0; float zm = 0.0;\n"
            + surface_block("p00", "z00") + surface_block("p11", "z11") + surface_block("pm", "zm") +
            " float zs = upper ? z00 + (z11 - zm) * f.x + (zm - z00) * f.y : z00 + (zm - z00) * f.x + (z11 - zm) * f.y;\n"
            " startUnder = pn.z < zs;\n"
            "}\n"
            # 水中路径=起点到场景点。场景深度里有水面网格的背面，所以朝上看时路径自然截到水面；水面本身(含透过它看到的天空)由水面材质画。
            "float3 ray = pw - CamPos;\n"
            "float rayLength = max(length(ray), 0.001);\n"
            "float3 dv = ray / rayLength;\n"
            "float path = startUnder ? min(rayLength, 1000000.0) : 0.0;\n"
            "float3 transmit = exp(-Absorb.rgb * path);\n"
            "float fogT = exp(-Fog.x * path);\n"
            # 水体散射的亮度=散射颜色×落到水面的照度/π(和被同样的光照着的漫反射面同一个算法，单位和场景一致)。
            # 不要乘预曝光：色调映射之前的后处理材质，引擎读场景颜色时已经除掉预曝光、输出时再乘回去(PostProcessMaterialShaders.usf)，
            # 材质里看到的就是真实亮度。以前的版本多乘了一次，雾暗了上万倍，才需要"放大600倍"去凑。
            # 相机越深越暗，朝上看亮、朝下看暗。不再有固定放大倍数，昼夜/月光/天气由照度带进来。
            "float camDepth = max(State.y - CamPos.z, 0.0);\n"
            + light_block("lit") +
            "float3 fogRadiance = Scatter.rgb * lit * exp(-Fog.y * camDepth) * (1.0 + Fog.z * dv.z);\n"
            "float3 result = sceneColor * transmit + fogRadiance * (1.0 - fogT);\n"
            "if (!(result.x == result.x) || !(result.y == result.y) || !(result.z == result.z)) result = sceneColor;\n"
            # 调试(State.z)：1直通 2起点在水下的区域染红 3水中路径灰度(100米=白)
            "float lum = max(dot(sceneColor, float3(0.2126, 0.7152, 0.0722)), dot(fogRadiance, float3(0.2126, 0.7152, 0.0722)));\n"
            # 4=屏幕顶上一条参考亮度：被同样的光照着的50%灰漫反射面该有的亮度(核对照度的单位用)
            "if (State.z > 3.5) { if (UV.y < 0.1) return float3(0.5, 0.5, 0.5) * lit; return sceneColor; }\n"
            "if (State.z > 2.5) return float3(1.0, 1.0, 1.0) * saturate(path / 10000.0) * lum * 4.0;\n"
            "if (State.z > 1.5) return startUnder ? lerp(sceneColor, float3(4.0, 0.0, 0.0) * lum, 0.6) : sceneColor;\n"
            "if (State.z > 0.5) return sceneColor;\n"
            "return result;")
    effect = make_custom(mat, "Underwater", code,
                         ["UV", "D", "Color", "CamPos", "T", "Lvl", "Amp", "Cell", "State", "Light", "Scatter", "Absorb", "Fog"],
                         unreal.CustomMaterialOutputType.CMOT_FLOAT3, -900, 400)
    connect(viewport_uv, "", effect, "UV")
    connect(scene_depth, "", effect, "D")
    connect(scene_color, "", effect, "Color")
    connect(cam_pos, "", effect, "CamPos")
    y = 600
    for in_name, param in (("T", "WaterTime"), ("Lvl", "WaterCornerLevels"), ("Amp", "WaterCornerAmplitudes"), ("Cell", "WaterCell"),
                           ("State", "WaterState"), ("Light", "WaterLight"), ("Scatter", "WaterScatter"), ("Absorb", "WaterAbsorption"),
                           ("Fog", "WaterFog")):
        connect(collection_param(mat, mpc, param, -1400, y), "", effect, in_name)
        y += 140
    mel.connect_material_property(effect, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    recompile_and_save(mat, "%s/PP_Underwater" % PACKAGE_DIR)
    return mat


def main():
    if not unreal.EditorAssetLibrary.does_directory_exist(PACKAGE_DIR):
        unreal.EditorAssetLibrary.make_directory(PACKAGE_DIR)
    mpc = build_mpc()
    has_ripple = build_ripple()
    func = build_function(mpc)
    build_surface(mpc, func, has_ripple)
    build_underwater(mpc)
    if problems:
        warn("finished with %d problem(s), see PROBLEM lines above" % len(problems))
    else:
        warn("finished OK")


main()
