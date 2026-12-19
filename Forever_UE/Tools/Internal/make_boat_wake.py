# 生成船尾水花的两个 Niagara 系统(ABoatElement 用，见 Source/Forever/Element/BoatElement.md"船尾水花")：
#   /Game/Asset/Effects/Vehicle/NS_BoatFoam    低速就有：船尾水面翻起来的一小团白沫，颗粒大、飞不高、慢慢变大淡掉
#   /Game/Asset/Effects/Vehicle/NS_BoatSpray   开快了才有：往后上方甩出去的一小团水花，颗粒小、飞得高、落回水面
# 两个都是"一次性的一小团"：第 0 秒喷出几颗、不循环。船每开过一小段距离，C++ 就在船尾水面放一团，放下后留在原地
# (轻量发射器的粒子只能跟着自己的组件走，一个一直挂在船上的组件拖不出尾迹)，所以开过去身后是一道，开得越快放得越密。
# 做法和 Sample 坦克的排气烟一样(Forever_Mod/Sample/UE/Sample/Scripts/make_tank_blueprints.py 的 make_effects)：从引擎模板
# FountainLightweight(轻量/无状态发射器)各复制一份，再用 unreal.ForeverAssetTools.set_subobject_property 改发射器各模块的参数。
# 运行(关掉打开着的编辑器；可重复运行，已有的资产原地更新参数)：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 BOATWAKE，最后一行 "done ok" 才算成功。
# 两个系统的精灵渲染器都换成自己的材质 M_BoatWake(2026-12-17：引擎默认粒子材质从水下看是一排深色硬边半圆)：
# 和默认材质一样不受光、叠加混合(颜色=粒子颜色，只加亮度；做成普通半透明会挡住更亮的水面变成暗色污迹)、圆形柔边、
# 贴着船体按深度淡出，像素在水面以下(MPC_Water.WaterBaseLevel，相机所在格的水位)就完全透明——
# 从水下只能隔着水面看到水面上那团白沫(水下后处理按穿出水面的像素画成一片亮斑)。
import traceback

import unreal

PACKAGE_DIR = '/Game/Asset/Effects/Vehicle'
WAKE_MATERIAL = PACKAGE_DIR + '/M_BoatWake'
WATER_MPC = '/Game/Asset/Terrain/Water/MPC_Water'
asset_tools = unreal.ForeverAssetTools


def log(text):
    unreal.log_warning('BOATWAKE ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


def copy_niagara(template, name):
    path = PACKAGE_DIR + '/' + name
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        need(unreal.EditorAssetLibrary.duplicate_asset('/Niagara/DefaultAssets/Templates/Systems/' + template, path), 'duplicate ' + template)
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        log('copied niagara template %s -> %s' % (template, path))
    return need(unreal.EditorAssetLibrary.load_asset(path), 'load ' + path)


def tune_niagara(system, settings):
    """settings: [(子对象类名, 属性名, 值的文本写法)]。子对象按类名在资产里找(每种模块只有一个)。"""
    for class_name, prop, value in settings:
        found = [entry for entry in asset_tools.list_subobjects(system, class_name) if entry.endswith('(%s)' % class_name)]
        need(len(found) == 1, 'exactly one %s in %s (found %d)' % (class_name, system.get_name(), len(found)))
        need(asset_tools.set_subobject_property(system, found[0].rsplit(' (', 1)[0], prop, value), 'set %s.%s' % (class_name, prop))
    unreal.EditorAssetLibrary.save_asset(system.get_path_name().split('.')[0], only_if_is_dirty=False)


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


def spawn_rate(rate):
    return '((Type=Rate,Rate=(Min=%f,Max=%f,ChannelConstantsAndRanges=(%f))))' % (rate, rate, rate)


def spawn_burst(count):
    """第 0 秒一次喷出 count 个粒子。"""
    return '((Type=Burst,SpawnTime=0.0,Amount=(Min=%d,Max=%d)))' % (count, count)


def once(duration):
    """发射器只跑一轮(不循环)，这一轮长 duration 秒；粒子按各自的寿命自然消失。"""
    return '(LoopBehavior=Once,LoopDuration=(Min=%f,Max=%f,Mode=UniformConstant,ChannelConstantsAndRanges=(%f)))' % (duration, duration, duration)


def size_curve(start, end, samples=8):
    """粒子大小随寿命从 start 倍变到 end 倍(先快后慢)。"""
    values = [start + (end - start) * (1.0 - (1.0 - k / (samples - 1.0)) ** 2) for k in range(samples)]
    lut = ','.join('(X=%f,Y=%f)' % (v, v) for v in values)
    keys = ','.join('(Time=%f,Value=%f)' % (k / (samples - 1.0), v) for k, v in enumerate(values))
    return '(Values=(%s),ValuesTimeRange=(X=0.0,Y=1.0),Mode=UniformCurve,ChannelCurves=((Keys=(%s))))' % (lut, keys)


def cone_backward(pitch):
    """模板的锥形速度朝 +Z(往上喷)；绕 Y 轴转 pitch 度让它往船尾(-X)倒，0=竖直向上，90=水平向后。"""
    return '(Pitch=%f,Yaw=0.000000,Roll=0.000000)' % pitch


# 这个工程的场景曝光很高(白天亮度上万尼特)，粒子颜色就是自发光亮度：坦克的深灰排气烟给的是 60；
# 白色水花给到 900 时是一团发光的白球(2026-12-10 截图)，200 上下才像水。
WHITE = 200.0

FOAM = [
    ('NiagaraStatelessEmitter', 'EmitterState', once(0.2)),
    ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_burst(4)),
    ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(1.6, 2.6)),
    ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(70.0, 130.0)),
    ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(WHITE, WHITE, WHITE * 1.05, 0.45)),
    ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(60.0, 180.0)),
    ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '70.0'),
    ('NiagaraStatelessModule_AddVelocity', 'ConeRotation', cone_backward(35.0)),
    ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, -300.0)),
    ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(1.5)),
    ('NiagaraStatelessModule_ScaleSpriteSize', 'ScaleDistribution', size_curve(0.6, 2.6)),
    ('NiagaraStatelessModule_ScaleSpriteSize', 'bModuleEnabled', 'True'),
]

SPRAY = [
    ('NiagaraStatelessEmitter', 'EmitterState', once(0.2)),
    ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_burst(6)),
    ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(0.7, 1.3)),
    ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(25.0, 55.0)),
    ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(WHITE, WHITE, WHITE * 1.05, 0.6)),
    ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(350.0, 750.0)),
    ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '22.0'),
    ('NiagaraStatelessModule_AddVelocity', 'ConeRotation', cone_backward(55.0)),
    ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, -980.0)),
    ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(0.6)),
    ('NiagaraStatelessModule_ScaleSpriteSize', 'ScaleDistribution', size_curve(0.7, 2.0)),
    ('NiagaraStatelessModule_ScaleSpriteSize', 'bModuleEnabled', 'True'),
]


WAKE_OPACITY_CODE = r"""
float2 d = (UV - 0.5) * 2.0;
float r = saturate(1.0 - dot(d, d));          // 圆形柔边：中心1，边上0
float under = saturate((WorldZ - Base) / 15.0); // 水面以下(低于水位)透明，水面上15cm内渐出
return saturate(Alpha) * r * r * under * Fade;
"""


def build_wake_material():
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary
    if eal.does_asset_exist(WAKE_MATERIAL):
        eal.delete_asset(WAKE_MATERIAL)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_BoatWake', PACKAGE_DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)   # 同引擎默认粒子材质：只加亮度，不挡后面
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('used_with_niagara_sprites', True)

    def node(cls, x, y):
        return mel.create_material_expression(m, cls, x, y)

    color = node(unreal.MaterialExpressionParticleColor, -800, 0)
    uv = node(unreal.MaterialExpressionTextureCoordinate, -800, 200)
    world = node(unreal.MaterialExpressionWorldPosition, -800, 300)
    world_z = node(unreal.MaterialExpressionComponentMask, -600, 300)
    world_z.set_editor_property('r', False)
    world_z.set_editor_property('g', False)
    world_z.set_editor_property('b', True)
    mel.connect_material_expressions(world, '', world_z, '')
    base = node(unreal.MaterialExpressionCollectionParameter, -800, 400)
    base.set_editor_property('collection', need(unreal.load_asset(WATER_MPC), 'load ' + WATER_MPC))
    base.set_editor_property('parameter_name', 'WaterBaseLevel')
    fade = node(unreal.MaterialExpressionDepthFade, -600, 500)
    fade.set_editor_property('fade_distance_default', 60.0)

    custom = node(unreal.MaterialExpressionCustom, -300, 200)
    custom.set_editor_property('code', WAKE_OPACITY_CODE)
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    custom.set_editor_property('description', 'BoatWakeOpacity')
    inputs = []
    for n in ('UV', 'Alpha', 'WorldZ', 'Base', 'Fade'):
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    custom.set_editor_property('inputs', inputs)
    need(mel.connect_material_expressions(color, 'A', custom, 'Alpha'), 'connect Alpha')  # 粒子颜色节点默认输出是RGB，透明度走A引脚
    for src, pin in ((uv, 'UV'), (world_z, 'WorldZ'), (base, 'Base'), (fade, 'Fade')):
        need(mel.connect_material_expressions(src, '', custom, pin), 'connect ' + pin)

    need(mel.connect_material_property(color, 'RGB', unreal.MaterialProperty.MP_EMISSIVE_COLOR), 'emissive')
    need(mel.connect_material_property(custom, '', unreal.MaterialProperty.MP_OPACITY), 'opacity')
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    log('built ' + WAKE_MATERIAL)
    return m


def main():
    unreal.EditorAssetLibrary.make_directory(PACKAGE_DIR)
    build_wake_material()
    material_text = "/Script/Engine.Material'%s.M_BoatWake'" % WAKE_MATERIAL
    for name, settings in (('NS_BoatFoam', FOAM), ('NS_BoatSpray', SPRAY)):
        system = copy_niagara('FountainLightweight', name)
        tune_niagara(system, settings)
        renderers = [e.rsplit(' (', 1)[0] for e in asset_tools.list_subobjects(system, 'NiagaraSpriteRendererProperties') if e.endswith('(NiagaraSpriteRendererProperties)')]
        need(len(renderers) == 1, 'one sprite renderer in ' + name)
        need(asset_tools.set_subobject_property(system, renderers[0], 'Material', material_text), 'set renderer material ' + name)
        unreal.EditorAssetLibrary.save_asset(system.get_path_name().split('.')[0], only_if_is_dirty=False)
        emitter = [e for e in asset_tools.list_subobjects(system, 'NiagaraStatelessEmitter') if e.endswith('(NiagaraStatelessEmitter)')][0].rsplit(' (', 1)[0]
        for line in asset_tools.dump_subobject(system, emitter):
            if line.startswith(('SpawnInfos=', 'EmitterState=')):
                log('%s %s' % (name, line[:200]))
        velocity = [e for e in asset_tools.list_subobjects(system, 'NiagaraStatelessModule_AddVelocity') if e.endswith('(NiagaraStatelessModule_AddVelocity)')][0].rsplit(' (', 1)[0]
        for line in asset_tools.dump_subobject(system, velocity):
            if line.startswith('ConeRotation='):
                log('%s %s' % (name, line))
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
