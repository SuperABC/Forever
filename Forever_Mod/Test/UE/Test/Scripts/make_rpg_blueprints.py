# 生成火箭筒(weapon_rpg，Test mod)的火箭弹蓝图和尾焰特效，放在 /Test/RPG7/ 下(2026-12-11，代替主程序里删掉的 AForeverRocketProjectile)。可重复跑。
#   Effects/NS_RocketSmoke   尾烟：从引擎 Niagara 模板 FountainLightweight 复制一份改参数(灰、慢慢变淡)
#   Effects/NS_RocketFlame   尾焰：同一个模板，亮橙色、很短命的大粒子
#   Actor/BP_RPG7Rocket      火箭弹(父类普通 Actor，同坦克炮弹 BP_TankShell 的做法)：
#   Sound/SA_RocketLaunch    发射声的距离衰减设置
#       - 组件：碰撞球(根)、SM_RPG7_Rocket 网格、ProjectileMovement(无重力、旋转跟着速度)、发射声(rocket_launch，3D，跟着火箭弹走)、
#         飞行声(rocket_flight，循环)、尾烟、尾焰
#       - BeginPlay：不和发射者碰撞
#       - Tick：沿速度方向加速，到 MAX_SPEED 为止(ProjectileMovement 本身没有加速度)
#       - 撞到东西：登记局部变量 position/normal/center -> ApplyChange(爆炸特效+爆炸声+范围伤害) -> 销毁自己。
#         范围伤害的凶手/武器取 $$self.user.shooter/$$self.user.weapon：$$self 是发射它的 weapon_rpg 脚本(spawn_actor 生成时登记)，那里开火时记下的
#       - 飞了 LIFE_SECONDS 秒还没撞到东西就自己消失(不爆炸)
# 脚本(Forever_Mod/Test/Resource/weapon_rpg.script)只负责开火：记开火者、spawn_actor 放出这个蓝图。
#
# 在**主工程**的编辑器里跑(要用 ForeverTools 模块)，脚本自己把 Test 插件内容目录挂成 /Test，两个编辑器都要关着。先跑过 move_rpg7.py：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 RPGBP，最后一行 "done ok" 才算成功。之后跑迷你工程的 pak.bat，打包版才用得上。
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Test', 'Content')).replace('\\', '/')
ROOT = '/Test/RPG7'
tools = unreal.ForeverBlueprintTools
asset_tools = unreal.ForeverAssetTools
M = unreal.MathLibrary

# ---- 可调参数(原 C++ 火箭弹 AForeverRocketProjectile/BP_RPG7Rocket 的值) ----
INITIAL_SPEED = 1500.0     # 出膛速度，厘米/秒
MAX_SPEED = 9000.0         # 加速到这个速度为止
ACCELERATION = 6000.0      # 厘米/秒²
LIFE_SECONDS = 8.0         # 这么久没撞到东西就消失
# 发射声的距离衰减(引擎 FSoundAttenuationSettings 的文本写法，数值同坦克炮弹爆炸声)：离火箭弹 20 米内原音量，之后衰减到 400 米处 -50 分贝。
LAUNCH_ATTENUATION = ('(bAttenuate=True,bSpatialize=True,DistanceAlgorithm=NaturalSound,AttenuationShape=Sphere,'
                      'dBAttenuationAtMax=-50.0,AttenuationShapeExtents=(X=2000.0,Y=0.0,Z=0.0),FalloffDistance=40000.0)')
REPORT_OFFSET = 10.0       # 范围伤害的中心沿撞击面法线往外挪这么多：判遮挡的射线不会被爆心贴着的那面墙挡住(特效仍放在撞击点)

HIT_CHANGES = (
    '[ { "type": "spawn_effect", "effect": "\\"/Test/T-34-85/Effects/BP_ShellExplosion\\"", "position": "$$local.position", "normal": "$$local.normal" },'
    ' { "type": "sound_effect", "sound": "\\"' + ROOT + '/Sound/rocket_explosion\\"", "position": "$$local.position" },'
    ' { "type": "area_damage", "position": "$$local.center", "radius": "800", "damage": "250", "occlusion": "true", "power": "1",'
    ' "source": "$$self.user.shooter", "weapon": "$$self.user.weapon" } ]')


def log(text):
    unreal.log_warning('RPGBP ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


class Graph:
    """同 make_tank_blueprints.py 的 Graph：('节点id', '引脚名') = 连线；其它 = 引脚默认值文本。"""

    def __init__(self, blueprint):
        self.bp = blueprint
        tools.clear_event_graph(blueprint)

    def _apply(self, node, pins):
        for pin, value in (pins or {}).items():
            if isinstance(value, tuple):
                need(tools.connect(self.bp, value[0], value[1], node, pin), 'connect -> %s' % pin)
            else:
                need(tools.set_pin_default(self.bp, node, pin, str(value)), 'default %s' % pin)

    def event(self, name):
        return need(tools.add_event(self.bp, name), 'event ' + name)

    def call(self, owner, function, pins=None):
        node = need(tools.add_call(self.bp, owner, function), 'call ' + function)
        self._apply(node, pins)
        return node

    def value(self, owner, function, pins=None, out='ReturnValue'):
        return (self.call(owner, function, pins), out)

    def get(self, name):
        return (need(tools.add_variable_get(self.bp, name), 'get ' + name), name)

    def prop_get(self, owner, name, target):
        node = need(tools.add_property_get(self.bp, owner, name), 'property get ' + name)
        self._apply(node, {'self': target})
        return (node, name)

    def prop_set(self, owner, name, target, value):
        node = need(tools.add_property_set(self.bp, owner, name), 'property set ' + name)
        self._apply(node, {'self': target, name: value})
        return node

    def chain(self, *steps):
        previous = steps[0]
        for step in steps[1:]:
            source = previous if isinstance(previous, tuple) else (previous, 'then')
            target = step[0] if isinstance(step, tuple) else step
            need(tools.connect(self.bp, source[0], source[1], target, 'execute'), 'exec link')
            previous = target
        return previous

    def finish(self):
        errors = tools.compile_and_save(self.bp)
        if errors:
            log('compile messages for %s:\n%s' % (self.bp.get_name(), errors))
        need('Error' not in errors, 'compile ' + self.bp.get_name())
        return tools.dump_event_graph(self.bp)


# ---- Niagara(同 make_tank_blueprints.py 的写法) ----
def copy_niagara(template, name):
    path = ROOT + '/Effects/' + name
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        need(unreal.EditorAssetLibrary.duplicate_asset('/Niagara/DefaultAssets/Templates/Systems/' + template, path), 'duplicate ' + template)
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    return need(unreal.EditorAssetLibrary.load_asset(path), 'load ' + path)


def tune_niagara(system, settings):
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


def make_effects():
    # 尾烟：灰、中等大小、几乎不往外喷，靠火箭弹往前飞拉成一条线；场景曝光高，颜色值就是亮度(同坦克排气烟)。
    smoke = copy_niagara('FountainLightweight', 'NS_RocketSmoke')
    tune_niagara(smoke, [
        ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_rate(90.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(0.8, 1.4)),
        ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(20.0, 45.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(70.0, 70.0, 70.0, 0.6)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(10.0, 40.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '30.0'),
        ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, 25.0)),
        ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(1.5)),
    ])
    # 尾焰：亮橙色、很短命，贴在尾巴上闪。
    flame = copy_niagara('FountainLightweight', 'NS_RocketFlame')
    tune_niagara(flame, [
        ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_rate(120.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(0.04, 0.09)),
        ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(22.0, 40.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(60000.0, 22000.0, 3000.0, 1.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(0.0, 30.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '20.0'),
        ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, 0.0)),
        ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(0.0)),
    ])
    return smoke, flame


def make_launch_attenuation():
    path = ROOT + '/Sound/SA_RocketLaunch'
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        attenuation = unreal.EditorAssetLibrary.load_asset(path)
    else:
        attenuation = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            'SA_RocketLaunch', ROOT + '/Sound', unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    need(attenuation, 'attenuation asset')
    need(asset_tools.set_subobject_property(attenuation, 'SA_RocketLaunch', 'Attenuation', LAUNCH_ATTENUATION), 'attenuation settings')
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    return attenuation


def make_rocket(smoke, flame):
    bp = need(tools.get_or_create_blueprint(ROOT + '/Actor/BP_RPG7Rocket', unreal.Actor), 'BP_RPG7Rocket')
    rocket_mesh = need(unreal.EditorAssetLibrary.load_asset(ROOT + '/StaticMeshes/SM_RPG7_Rocket'), 'SM_RPG7_Rocket')
    box = rocket_mesh.get_bounding_box()
    length = box.max.x - box.min.x
    radius = max(box.max.y - box.min.y, box.max.z - box.min.z) * 0.5

    # 根组件就是碰撞球(ProjectileMovement 移动的是根组件)，中心=火箭弹中心；模型原点在尾端、弹头朝 +X，所以往后挪半个身长。
    collision = need(tools.add_component(bp, unreal.SphereComponent, 'Collision', 'None', 'None'), 'collision')
    collision.set_editor_property('sphere_radius', max(radius * 1.2, 6.0))
    collision.set_collision_profile_name('BlockAllDynamic')
    collision.set_collision_enabled(unreal.CollisionEnabled.QUERY_ONLY)
    collision.set_editor_property('can_character_step_up_on', unreal.CanBeCharacterBase.ECB_NO)
    mesh = need(tools.add_component(bp, unreal.StaticMeshComponent, 'Mesh', 'Collision', 'None'), 'mesh')
    mesh.set_editor_property('static_mesh', rocket_mesh)
    mesh.set_editor_property('relative_location', unreal.Vector(-box.min.x - length * 0.5, 0.0, 0.0))
    mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    tail = unreal.Vector(-length * 0.5, 0.0, 0.0)
    for name, system in (('Smoke', smoke), ('Flame', flame)):
        effect = need(tools.add_component(bp, unreal.NiagaraComponent, name, 'Collision', 'None'), name)
        effect.set_editor_property('asset', system)
        effect.set_editor_property('relative_location', tail)
        effect.set_editor_property('auto_activate', True)
    # 发射声：挂在火箭弹上，跟着它飞远。很近就撞上时火箭弹先没了，声音留在原处放完，不跟着掐断。
    launch = need(tools.add_component(bp, unreal.AudioComponent, 'LaunchSound', 'Collision', 'None'), 'launch sound')
    launch_wave = need(unreal.EditorAssetLibrary.load_asset(ROOT + '/Sound/rocket_launch'), 'rocket_launch')
    launch.set_editor_property('sound', launch_wave)
    launch.set_editor_property('attenuation_settings', make_launch_attenuation())
    # bStopWhenOwnerDestroyed 没开放给编辑器和 Python，用主工程的工具直接写组件模板。
    path = [entry.rsplit(' (', 1)[0] for entry in asset_tools.list_subobjects(bp, 'AudioComponent') if 'LaunchSound' in entry]
    need(len(path) == 1, 'one LaunchSound template (found %s)' % path)
    need(asset_tools.set_subobject_property(bp, path[0], 'bStopWhenOwnerDestroyed', 'False'), 'bStopWhenOwnerDestroyed')
    launch.set_editor_property('auto_activate', True)
    log('launch sound: %.2fs, %d channel(s), looping %s, attenuation %s' % (launch_wave.get_editor_property('duration'),
        launch_wave.get_editor_property('num_channels'), launch_wave.get_editor_property('looping'), launch.get_editor_property('attenuation_settings').get_name()))
    audio = need(tools.add_component(bp, unreal.AudioComponent, 'FlightSound', 'Collision', 'None'), 'flight sound')
    flight = need(unreal.EditorAssetLibrary.load_asset(ROOT + '/Sound/rocket_flight'), 'rocket_flight')
    if not flight.get_editor_property('looping'):
        flight.set_editor_property('looping', True)   # 飞行声要一直响到撞上(原 C++ 是没在播就重新 Play)
        unreal.EditorAssetLibrary.save_asset(ROOT + '/Sound/rocket_flight', only_if_is_dirty=False)
    audio.set_editor_property('sound', flight)
    audio.set_editor_property('auto_activate', True)
    movement = need(tools.add_component(bp, unreal.ProjectileMovementComponent, 'Movement', 'None', 'None'), 'movement')
    movement.set_editor_properties({
        'initial_speed': INITIAL_SPEED,
        'max_speed': MAX_SPEED,
        'projectile_gravity_scale': 0.0,
        'rotation_follows_velocity': True,
    })

    g = Graph(bp)
    library = unreal.load_class(None, '/Script/Forever.ForeverChangeLibrary')
    # 开始：不和发射者(Instigator=开火的玩家角色)碰撞，否则刚出膛就撞上自己。
    begin = g.event('ReceiveBeginPlay')
    g.chain(begin, g.call(unreal.PrimitiveComponent, 'IgnoreActorWhenMoving', {
        'self': g.get('Collision'), 'Actor': g.value(unreal.Actor, 'GetInstigator'), 'bShouldIgnore': 'true'}))
    # 每帧加速：新速度 = min(|v| + 加速度*dt, 最高速度)，方向不变。
    tick = g.event('ReceiveTick')
    velocity = g.prop_get(unreal.ProjectileMovementComponent, 'Velocity', g.get('Movement'))
    speed = g.value(M, 'FMin', {
        'A': g.value(M, 'Add_DoubleDouble', {'A': g.value(M, 'VSize', {'A': velocity}),
                                             'B': g.value(M, 'Multiply_DoubleDouble', {'A': str(ACCELERATION), 'B': (tick, 'DeltaSeconds')})}),
        'B': str(MAX_SPEED)})
    new_velocity = g.value(M, 'Multiply_VectorFloat', {'A': g.value(M, 'Normal', {'A': velocity}), 'B': speed})
    g.chain(tick, g.prop_set(unreal.ProjectileMovementComponent, 'Velocity', g.get('Movement'), new_velocity))
    # 撞到东西：登记撞击点/法线/伤害中心 -> 执行 Change -> 销毁自己。
    hit = g.event('ReceiveHit')
    center = g.value(M, 'Add_VectorVector', {'A': (hit, 'HitLocation'),
                                              'B': g.value(M, 'Multiply_VectorFloat', {'A': (hit, 'HitNormal'), 'B': str(REPORT_OFFSET)})})
    g.chain(hit,
            g.call(library, 'SetLocalVector', {'name': 'position', 'value': (hit, 'HitLocation')}),
            g.call(library, 'SetLocalVector', {'name': 'normal', 'value': (hit, 'HitNormal')}),
            g.call(library, 'SetLocalVector', {'name': 'center', 'value': center}),
            g.call(library, 'ApplyChange', {'change': HIT_CHANGES}),
            g.call(unreal.Actor, 'K2_DestroyActor'))
    dump = g.finish()
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('initial_life_span', LIFE_SECONDS)
    tools.compile_and_save(bp)
    return dump


def main():
    need(asset_tools.mount_content('/Test/', CONTENT), 'mount ' + CONTENT)
    need(unreal.EditorAssetLibrary.does_asset_exist(ROOT + '/StaticMeshes/SM_RPG7_Rocket'), 'run move_rpg7.py first')
    smoke, flame = make_effects()
    dump = make_rocket(smoke, flame)
    log('---- BP_RPG7Rocket: %d nodes' % sum(1 for line in dump.splitlines() if line.startswith('[')))
    for line in dump.splitlines():
        log('  ' + line)
    rocket = unreal.get_default_object(need(unreal.load_class(None, ROOT + '/Actor/BP_RPG7Rocket.BP_RPG7Rocket_C'), 'rocket class'))
    need(abs(rocket.get_editor_property('initial_life_span') - LIFE_SECONDS) < 1e-3, 'initial_life_span')
    for expected in ('in  bShouldIgnore = true', 'in  name = position', 'in  name = normal', 'in  name = center', 'in  Velocity <-', 'rocket_explosion'):
        need(expected in dump, 'rocket graph has %r' % expected)
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
