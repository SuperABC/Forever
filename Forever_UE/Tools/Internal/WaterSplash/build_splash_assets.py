# 生成碰水时溅起的水花(UForeverSplashFrameworkComponent 用，见 Source/Forever/Framework/ForeverSplashFrameworkComponent.md)：
#   /Game/Asset/Effects/Water/T_WaterSplash         四种水花精灵(make_splash_textures.py 生成)
#   /Game/Asset/Effects/Water/M_WaterSplash         水花材质：受光的半透明
#   /Game/Asset/Effects/Water/NS_WaterSplashSmall   脚步、小物件
#   /Game/Asset/Effects/Water/NS_WaterSplashBullet  子弹：又细又高的一股
#   /Game/Asset/Effects/Water/NS_WaterSplashMedium  人跳进水里
#   /Game/Asset/Effects/Water/NS_WaterSplashLarge   车掉进水里、水面附近的爆炸
#   /Game/Asset/Effects/Water/NS_WaterSpray         有方向的喷溅(船头两侧)：往自己的 -X 方向斜着甩出去
# 五个粒子系统都是"一次性的一小团"：第 0 秒喷出一把、不循环，C++ 在水面上要溅的地方放一团。
# 做法同原来的船尾水花：从引擎模板 FountainLightweight(轻量/无状态发射器)各复制一份，再用 unreal.ForeverAssetTools.set_subobject_property
# 改发射器各模块的参数。顺手把旧的船尾水花资产(/Game/Asset/Effects/Vehicle 下的 NS_BoatFoam、NS_BoatSpray、M_BoatWake)删掉。
# 运行(关掉打开着的编辑器；可重复运行)：
#   <bpy_env 的 python> make_splash_textures.py <临时目录>
#   set WATER_SPLASH_TEX_DIR=<上面的目录>
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash -nosound
# 日志前缀 WATERSPLASH，最后一行 "done ok" 才算成功。
import os
import traceback

import unreal

PACKAGE_DIR = '/Game/Asset/Effects/Water'
MATERIAL = PACKAGE_DIR + '/M_WaterSplash'
TEXTURE = PACKAGE_DIR + '/T_WaterSplash'
WATER_MPC = '/Game/Asset/Terrain/Water/MPC_Water'
OLD_ASSETS = ['/Game/Asset/Effects/Vehicle/NS_BoatFoam', '/Game/Asset/Effects/Vehicle/NS_BoatSpray', '/Game/Asset/Effects/Vehicle/M_BoatWake']
asset_tools = unreal.ForeverAssetTools
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(text):
    unreal.log_warning('WATERSPLASH ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


def import_texture():
    source = os.path.join(os.environ.get('WATER_SPLASH_TEX_DIR', ''), 'T_WaterSplash.png')
    need(os.path.exists(source), 'find %s (run make_splash_textures.py and set WATER_SPLASH_TEX_DIR)' % source)
    task = unreal.AssetImportTask()
    for key, value in dict(filename=source, destination_path=PACKAGE_DIR, destination_name='T_WaterSplash', replace_existing=True, automated=True, save=False).items():
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = need(eal.load_asset(TEXTURE), 'import ' + TEXTURE)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    texture.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    eal.save_loaded_asset(texture, False)
    return texture


# 不透明度：精灵贴图的形状 x 粒子的透明度 x 贴着别的东西时按深度淡出；落回水里很深的不要
# (MPC_Water.WaterBaseLevel=相机所在格的平均水位，浪谷比它低约一米，所以放到水位以下一米再往下才淡掉：
# 从水面上看，水面以下的本来就被水面挡住；这一条只管从水下往上看时不要有一团团挂在水里的白东西)。
OPACITY_CODE = r"""
float under = saturate((WorldZ - Base + 160.0) / 60.0);
return saturate(Shape * Alpha * Fade) * under;
"""


def build_material(texture):
    if eal.does_asset_exist(MATERIAL):
        eal.delete_asset(MATERIAL)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_WaterSplash', PACKAGE_DIR, unreal.Material, unreal.MaterialFactoryNew())
    # 受光的半透明(按体积受光、不分方向)：亮度跟着太阳、天光、阴天、夜晚走。原来船尾那个是不受光的叠加发光，
    # 夜里也一样亮，从哪看都是一团发光的球。
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    m.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    m.set_editor_property('used_with_niagara_sprites', True)

    def node(cls, x, y):
        return mel.create_material_expression(m, cls, x, y)

    color = node(unreal.MaterialExpressionParticleColor, -900, 0)
    shape = node(unreal.MaterialExpressionParticleSubUV, -900, 200)   # 按粒子的子图编号取 2x2 里的一格
    shape.set_editor_property('texture', texture)
    world = node(unreal.MaterialExpressionWorldPosition, -900, 420)
    world_z = node(unreal.MaterialExpressionComponentMask, -700, 420)
    for channel, on in (('r', False), ('g', False), ('b', True), ('a', False)):
        world_z.set_editor_property(channel, on)
    mel.connect_material_expressions(world, '', world_z, '')
    base = node(unreal.MaterialExpressionCollectionParameter, -900, 520)
    base.set_editor_property('collection', need(unreal.load_asset(WATER_MPC), 'load ' + WATER_MPC))
    base.set_editor_property('parameter_name', 'WaterBaseLevel')
    fade = node(unreal.MaterialExpressionDepthFade, -700, 620)
    fade.set_editor_property('fade_distance_default', 25.0)

    custom = node(unreal.MaterialExpressionCustom, -350, 300)
    custom.set_editor_property('code', OPACITY_CODE)
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    custom.set_editor_property('description', 'WaterSplashOpacity')
    inputs = []
    for name in ('Shape', 'Alpha', 'WorldZ', 'Base', 'Fade'):
        item = unreal.CustomInput()
        item.set_editor_property('input_name', name)
        inputs.append(item)
    custom.set_editor_property('inputs', inputs)
    need(mel.connect_material_expressions(shape, 'A', custom, 'Shape'), 'connect Shape')
    need(mel.connect_material_expressions(color, 'A', custom, 'Alpha'), 'connect Alpha')
    for source, pin in ((world_z, 'WorldZ'), (base, 'Base'), (fade, 'Fade')):
        need(mel.connect_material_expressions(source, '', custom, pin), 'connect ' + pin)

    rough = node(unreal.MaterialExpressionConstant, -350, 520)
    rough.set_editor_property('r', 0.35)
    need(mel.connect_material_property(color, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR), 'base color')
    need(mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS), 'roughness')
    need(mel.connect_material_property(custom, '', unreal.MaterialProperty.MP_OPACITY), 'opacity')
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    log('built ' + MATERIAL)
    return m


def copy_niagara(name):
    path = PACKAGE_DIR + '/' + name
    if not eal.does_asset_exist(path):
        need(eal.duplicate_asset('/Niagara/DefaultAssets/Templates/Systems/FountainLightweight', path), 'duplicate template -> ' + path)
        eal.save_asset(path, only_if_is_dirty=False)
    return need(eal.load_asset(path), 'load ' + path)


def only_subobject(system, class_name):
    found = [entry for entry in asset_tools.list_subobjects(system, class_name) if entry.endswith('(%s)' % class_name)]
    need(len(found) == 1, 'exactly one %s in %s (found %d)' % (class_name, system.get_name(), len(found)))
    return found[0].rsplit(' (', 1)[0]


def range_float(low, high):
    return '(Min=%f,Max=%f,Mode=UniformRange,ChannelConstantsAndRanges=(%f,%f))' % (low, high, low, high)


def constant_float(value):
    return '(Min=%f,Max=%f,Mode=UniformConstant,ChannelConstantsAndRanges=(%f))' % (value, value, value)


def constant_vector(x, y, z):
    return '(Min=(X=%f,Y=%f,Z=%f),Max=(X=%f,Y=%f,Z=%f),Mode=NonUniformConstant,ChannelConstantsAndRanges=(%f,%f,%f))' % (x, y, z, x, y, z, x, y, z)


def sprite_size(low, high):
    return '(Min=(X=%f,Y=%f),Max=(X=%f,Y=%f),Mode=UniformRange,ChannelConstantsAndRanges=(%f,%f))' % (low, low, high, high, low, high)


def constant_color(r, g, b, a):
    one = '(R=%f,G=%f,B=%f,A=%f)' % (r, g, b, a)
    return '(Values=(%s,%s),Mode=NonUniformConstant,ChannelConstantsAndRanges=(%f,%f,%f,%f))' % (one, one, r, g, b, a)


def spawn_burst(count):
    """第 0 秒一次喷出 count 个粒子。"""
    return '((Type=Burst,SpawnTime=0.0,Amount=(Min=%d,Max=%d)))' % (count, count)


def once(duration):
    """发射器只跑一轮(不循环)，这一轮长 duration 秒；粒子按各自的寿命自然消失。"""
    return '(LoopBehavior=Once,LoopDuration=(Min=%f,Max=%f,Mode=UniformConstant,ChannelConstantsAndRanges=(%f)))' % (duration, duration, duration)


def size_curve(start, end, samples=8):
    """粒子大小随寿命从 start 倍变到 end 倍(先快后慢)：一把水甩出去越散越开。"""
    values = [start + (end - start) * (1.0 - (1.0 - k / (samples - 1.0)) ** 2) for k in range(samples)]
    lut = ','.join('(X=%f,Y=%f)' % (v, v) for v in values)
    keys = ','.join('(Time=%f,Value=%f)' % (k / (samples - 1.0), v) for k, v in enumerate(values))
    return '(Values=(%s),ValuesTimeRange=(X=0.0,Y=1.0),Mode=UniformCurve,ChannelCurves=((Keys=(%s))))' % (lut, keys)


def lean(pitch):
    """模板的锥形速度朝 +Z(往上喷)；绕 Y 轴转 pitch 度让它往 -X 倒，0=竖直向上，90=水平。"""
    return '(Pitch=%f,Yaw=0.000000,Roll=0.000000)' % pitch


# 受光材质里粒子颜色是反照率(0~1)，不是亮度。
WHITE = (0.90, 0.94, 1.0)


def recipe(count, life, size, speed, angle, pitch, drag, grow, alpha):
    return [
        ('NiagaraStatelessEmitter', 'EmitterState', once(0.2)),
        ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_burst(count)),
        ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(*life)),
        ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(*size)),
        ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(WHITE[0], WHITE[1], WHITE[2], alpha)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(*speed)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '%f' % angle),
        ('NiagaraStatelessModule_AddVelocity', 'ConeRotation', lean(pitch)),
        ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, -980.0)),
        ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(drag)),
        ('NiagaraStatelessModule_ScaleSpriteSize', 'ScaleDistribution', size_curve(*grow)),
        ('NiagaraStatelessModule_ScaleSpriteSize', 'bModuleEnabled', 'True'),
    ]


SYSTEMS = {
    # 精灵是"一簇水滴"的图，所以粒子个数就是簇数；簇本身不大、甩出去只散开一点，靠个数多把水花撑起来。
    #                              个数  寿命(秒)      大小(厘米)     初速(厘米/秒)    锥角  倾斜 阻力  大小变化     透明度
    'NS_WaterSplashSmall': recipe(14, (0.30, 0.65), (9.0, 22.0), (110.0, 340.0), 50.0, 0.0, 0.6, (0.7, 1.5), 0.95),
    'NS_WaterSplashMedium': recipe(34, (0.50, 1.00), (16.0, 44.0), (220.0, 640.0), 46.0, 0.0, 0.5, (0.7, 1.7), 0.95),
    'NS_WaterSplashLarge': recipe(64, (0.80, 1.60), (40.0, 110.0), (380.0, 1100.0), 38.0, 0.0, 0.35, (0.7, 1.9), 0.95),
    'NS_WaterSplashBullet': recipe(12, (0.30, 0.70), (7.0, 16.0), (260.0, 720.0), 11.0, 0.0, 0.5, (0.8, 1.4), 0.95),
    'NS_WaterSpray': recipe(16, (0.45, 0.90), (22.0, 55.0), (300.0, 700.0), 24.0, 55.0, 0.5, (0.7, 1.7), 0.9),
}


def main():
    eal.make_directory(PACKAGE_DIR)
    texture = import_texture()
    build_material(texture)
    material_text = "/Script/Engine.Material'%s.M_WaterSplash'" % MATERIAL
    for name, settings in SYSTEMS.items():
        system = copy_niagara(name)
        for class_name, prop, value in settings:
            need(asset_tools.set_subobject_property(system, only_subobject(system, class_name), prop, value), 'set %s.%s in %s' % (class_name, prop, name))
        renderer = only_subobject(system, 'NiagaraSpriteRendererProperties')
        need(asset_tools.set_subobject_property(system, renderer, 'Material', material_text), 'set renderer material ' + name)
        need(asset_tools.set_subobject_property(system, renderer, 'SubImageSize', '(X=2.000000,Y=2.000000)'), 'set sub image size ' + name)
        asset_tools.set_subobject_property(system, renderer, 'bCastShadows', 'False')
        # 每个粒子从 2x2 四格里随机挑一格，一直用到消失。挑不了(模块没有这个选项)就都用第一格，不算失败。
        sub_uv = only_subobject(system, 'NiagaraStatelessModule_SubUVAnimation')
        picked = (asset_tools.set_subobject_property(system, sub_uv, 'NumFrames', '4')
                  and asset_tools.set_subobject_property(system, sub_uv, 'AnimationMode', 'Random')
                  and asset_tools.set_subobject_property(system, sub_uv, 'RandomChangeInterval', '100.0')
                  and asset_tools.set_subobject_property(system, sub_uv, 'bModuleEnabled', 'True'))
        if not picked:
            log('%s: sub image module could not be set to random, every particle uses the first cell' % name)
        eal.save_asset(system.get_path_name().split('.')[0], only_if_is_dirty=False)
        for line in asset_tools.dump_subobject(system, sub_uv):
            if line.startswith(('AnimationMode=', 'NumFrames=', 'bModuleEnabled=')):
                log('%s sub image %s' % (name, line))
        log('built ' + name)
    for old in OLD_ASSETS:
        if eal.does_asset_exist(old):
            eal.delete_asset(old)
            log('deleted old ' + old)
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
