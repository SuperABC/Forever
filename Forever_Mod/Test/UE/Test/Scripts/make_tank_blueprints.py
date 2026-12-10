# 生成坦克(vehicle_tank，Test mod)的全部蓝图和特效资产，放在 /Test/T-34-85/ 下。可重复跑：已有的蓝图原地更新，事件图清空重建。
#   Effects/NS_Exhaust、NS_ShellBurst       从引擎自带的 Niagara 模板 FountainLightweight 各复制一份，再用脚本改发射器参数(排气烟 / 爆炸火球)
#   Effects/BP_ShellExplosion               爆炸特效 Actor：只有一个 Niagara 组件，4 秒后自毁
#   Actor/BP_TankWheel                      轮子参数(父类 ChaosVehicleWheel)
#   Actor/BP_TankShell                      炮弹 Actor(父类 Actor)：撞到东西 -> ApplyChange(特效+音效+范围伤害) -> 销毁自己
#   Actor/BP_TankElement                    坦克(父类主程序的 VehicleElement)：差速转向、炮塔跟镜头、履带动画、开炮、排气烟
# 节点图靠主工程的编辑器模块 ForeverTools 的 unreal.ForeverBlueprintTools 生成(见 Forever_UE/Source/ForeverTools/ForeverTools.md)。
# 设计、可调参数、已知限制见 Forever_Mod/Test/Cpp/Test/vehicle_tank.md；骨骼和轮子位置来自 Saved/TankRig/rig.json(make_tank_glb.py 写的)。
#
# 在**主工程**的编辑器里跑(要用主工程的类和 ForeverTools 模块；Test 的迷你工程里只有预编译的 Forever 模块，没有这些工具)。
# 脚本自己把 Test 插件的内容目录挂成 /Test，生成的资产直接存进 Test 的插件目录。主工程和迷你工程的编辑器都要关着：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 之后跑迷你工程的 pak.bat，打包版的游戏才用得上。
# 日志前缀 TANKBP，最后一行 "done ok" 才算成功。
import json
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Test', 'Content')).replace('\\', '/')
ROOT = '/Test/T-34-85'
RIG = os.path.normpath(os.path.join(HERE, '..', 'Saved', 'TankRig', 'rig.json'))
tools = unreal.ForeverBlueprintTools
asset_tools = unreal.ForeverAssetTools
M = unreal.MathLibrary

# ---- 可调参数(蓝图变量的默认值；之后在编辑器里改蓝图的变量也行，但重新跑本脚本会改回这里的值) ----
MASS = 20000.0             # 千克。真车 32 吨，取小一些，免得把别的车撞飞得太夸张
MAX_SPEED = 900.0          # 前进最高速度，厘米/秒(约 32 公里/小时)
REVERSE_SPEED = 350.0      # 倒车最高速度
TURN_SPEED = 220.0         # 转向时两条履带各加减的速度；原地转的角速度约 = 2*TURN_SPEED/履带间距(262) 弧度/秒
HIGH_SPEED_TURN_SCALE = 0.3  # 车速到最高速度时转向量乘的系数(中间线性过渡)：全速时还按原地转的力度拧会甩尾打转
DRIVE_GAIN = 80.0          # 每个轮子：扭矩 = 增益 * (目标速度 - 当前轮速)，牛·米 每 厘米/秒
MAX_TORQUE = 14000.0       # 每个轮子的扭矩上限，牛·米
TURRET_SPEED = 30.0        # 炮塔转动角速度，度/秒
GUN_SPEED = 15.0           # 炮管俯仰角速度，度/秒
GUN_PITCH_OFFSET = 8.0     # 镜头一般俯视车身，炮管仰角 = 镜头俯仰 + 这个值，再限幅
GUN_PITCH_MIN = -5.0
GUN_PITCH_MAX = 20.0
FIRE_INTERVAL = 3.0        # 两炮之间的间隔，秒
TRACK_LINK_PITCH = 17.2    # 履带板节距，厘米(72 块一圈)
WHEEL_RADIUS = 48.0        # 负重轮的物理半径：轮心离地高度(模型轮子半径 43.9 + 履带板厚度)，这样履带底面正好贴地
SHELL_SPEED = 8000.0       # 炮弹蓝图自己的默认初速度(脚本里 spawn_actor 的 speed 会覆盖)

# 炮弹命中后直接执行的 Change(写法同 .script 的 "changes")：特效在 Test 里，音效借用主程序的。
SHELL_HIT_CHANGES = (
    '[ { "type": "spawn_effect", "effect": "\\"' + ROOT + '/Effects/BP_ShellExplosion\\"", "position": "$$local.position", "normal": "$$local.normal" },'
    ' { "type": "sound_effect", "sound": "\\"/Game/Asset/Sound/rocket_explosion\\"", "position": "$$local.position" },'
    ' { "type": "area_damage", "position": "$$local.position", "radius": "600", "damage": "200", "occlusion": "true", "power": "1" } ]')


def log(text):
    unreal.log_warning('TANKBP ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


class Graph:
    """在一个蓝图的事件图里加节点的小封装。值的写法：('节点id', '引脚名') = 连线；其它 = 引脚默认值的文本。"""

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
        """纯函数节点，返回它的输出引脚。"""
        return (self.call(owner, function, pins), out)

    def get(self, name):
        return (need(tools.add_variable_get(self.bp, name), 'get ' + name), name)

    def set(self, name, value):
        node = need(tools.add_variable_set(self.bp, name), 'set ' + name)
        self._apply(node, {name: value})
        return node

    def branch(self, condition):
        node = need(tools.add_branch(self.bp), 'branch')
        self._apply(node, {'Condition': condition})
        return node

    def sequence(self, outputs):
        return need(tools.add_sequence(self.bp, outputs), 'sequence')

    def chain(self, *steps):
        """按顺序连执行线。每一项是节点id(用它的 then 输出)或 ('节点id', '输出引脚名')；被连的一方用 execute 输入。"""
        previous = steps[0]
        for step in steps[1:]:
            source = previous if isinstance(previous, tuple) else (previous, 'then')
            target = step[0] if isinstance(step, tuple) else step
            need(tools.connect(self.bp, source[0], source[1], target, 'execute'), 'exec link')
            previous = step if not isinstance(step, tuple) else step[0]
        return previous

    # 常用数学
    def mul(self, a, b): return self.value(M, 'Multiply_DoubleDouble', {'A': a, 'B': b})
    def add(self, a, b): return self.value(M, 'Add_DoubleDouble', {'A': a, 'B': b})
    def sub(self, a, b): return self.value(M, 'Subtract_DoubleDouble', {'A': a, 'B': b})
    def div(self, a, b): return self.value(M, 'Divide_DoubleDouble', {'A': a, 'B': b})

    def finish(self):
        errors = tools.compile_and_save(self.bp)
        if errors:
            log('compile messages for %s:\n%s' % (self.bp.get_name(), errors))
        need('Error' not in errors, 'compile ' + self.bp.get_name())
        return tools.dump_event_graph(self.bp)


def cdo(blueprint):
    return unreal.get_default_object(blueprint.generated_class())


def save_plain(blueprint):
    """没有节点图的蓝图：编译存盘。"""
    errors = tools.compile_and_save(blueprint)
    need('Error' not in errors, 'compile %s: %s' % (blueprint.get_name(), errors))


def copy_niagara(template, name):
    path = ROOT + '/Effects/' + name
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        need(unreal.EditorAssetLibrary.duplicate_asset('/Niagara/DefaultAssets/Templates/Systems/' + template, path), 'duplicate ' + template)
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        log('copied niagara template %s -> %s' % (template, path))
    return need(unreal.EditorAssetLibrary.load_asset(path), 'load ' + path)


def tune_niagara(system, settings):
    """改轻量发射器(模板里的那个无状态发射器)各模块的参数。settings: [(子对象类名, 属性名, 值的文本写法)]。
    子对象按类名在资产里找(每种模块只有一个)；值的写法同 unreal.ForeverAssetTools.dump_subobject 的输出。
    分布类型的值要把 Min/Max(运行时用)和 ChannelConstantsAndRanges(编辑器界面用)写成一致的。"""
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
    # 这个工程的场景曝光很高(白天亮度上万尼特)：引擎模板里亮度为 1 的粒子在画面里是又小又暗的点，所以两个特效都自己定参数。
    # 排气烟：深灰、大颗、慢慢往上飘。粒子颜色是自发光亮度，深色烟给一个不大的值就行。
    exhaust = copy_niagara('FountainLightweight', 'NS_Exhaust')
    tune_niagara(exhaust, [
        ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_rate(24.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(1.0, 1.8)),
        ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(35.0, 60.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(60.0, 60.0, 60.0, 0.5)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(90.0, 180.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '40.0'),
        ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, 60.0)),   # 往上飘
        ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(1.2)),
    ])
    # 爆炸：一小会儿的高亮火球向四周喷。颜色值就是亮度，要盖过场景曝光得给到上万。
    burst = copy_niagara('FountainLightweight', 'NS_ShellBurst')
    tune_niagara(burst, [
        ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_rate(260.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(0.35, 0.8)),
        ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(60.0, 150.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(60000.0, 22000.0, 3000.0, 1.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(250.0, 1100.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '85.0'),
        ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, -500.0)),
        ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(2.0)),
    ])
    return exhaust, burst


def make_wheel():
    bp = need(tools.get_or_create_blueprint(ROOT + '/Actor/BP_TankWheel', unreal.ChaosVehicleWheel), 'BP_TankWheel')
    wheel = cdo(bp)
    wheel.set_editor_properties({
        'wheel_radius': WHEEL_RADIUS,
        'wheel_width': 40.0,
        'wheel_mass': 150.0,
        # 履带车不靠轮子转向：轮子不跟着转向输入摆。max_steer_angle 留一个名义值，只给 AI 驾驶换算"方向盘打多少"用。
        'affected_by_steering': False,
        'max_steer_angle': 35.0,
        'affected_by_engine': False,      # 不用 Chaos 的引擎，扭矩由蓝图按轮覆盖(DriveWheelsAtSpeed)
        'affected_by_brake': True,
        'affected_by_handbrake': True,    # 没人开时的驻车靠它
        'max_brake_torque': 30000.0,
        'max_hand_brake_torque': 60000.0,
        'friction_force_multiplier': 3.0,
        # 原地转向时前后的负重轮必须能横向滑动：侧向抓地力调低，否则两条履带对着拧也转不动。
        'side_slip_modifier': 0.35,
        'cornering_stiffness': 600.0,
        # 悬挂：弹簧从"完全伸出"(轮子比模型位置低 max_drop)开始受压，每个轮子承重 MASS*9.8/10 牛。
        # 刚度取"静止时正好压缩 max_drop"，这样停稳后轮子在模型里的位置、履带底面贴地；再往上还有 max_raise 的行程。
        'spring_rate': MASS * 9.8 / 10.0 / 10.0,
        'spring_preload': 0.0,
        'suspension_max_raise': 15.0,
        'suspension_max_drop': 10.0,
        'suspension_damping_ratio': 0.7,
    })
    save_plain(bp)
    return bp.generated_class()


def make_explosion(system):
    bp = need(tools.get_or_create_blueprint(ROOT + '/Effects/BP_ShellExplosion', unreal.Actor), 'BP_ShellExplosion')
    niagara = need(tools.add_component(bp, unreal.NiagaraComponent, 'Explosion', 'None', 'None'), 'explosion component')
    niagara.set_editor_property('asset', system)
    niagara.set_editor_property('auto_activate', True)
    cdo(bp).set_editor_property('initial_life_span', 1.2)   # 火球喷 1.2 秒，Actor 随后自毁
    save_plain(bp)


def make_shell():
    bp = need(tools.get_or_create_blueprint(ROOT + '/Actor/BP_TankShell', unreal.Actor), 'BP_TankShell')
    # 根组件就是碰撞球：UProjectileMovementComponent 移动的是根组件，扫到东西会触发 Actor 的 Hit 事件。只做查询不参与物理。
    collision = need(tools.add_component(bp, unreal.SphereComponent, 'Collision', 'None', 'None'), 'shell collision')
    collision.set_editor_property('sphere_radius', 12.0)
    collision.set_collision_profile_name('BlockAllDynamic')
    collision.set_collision_enabled(unreal.CollisionEnabled.QUERY_ONLY)
    collision.set_editor_property('can_character_step_up_on', unreal.CanBeCharacterBase.ECB_NO)
    mesh = need(tools.add_component(bp, unreal.StaticMeshComponent, 'Mesh', 'Collision', 'None'), 'shell mesh')
    mesh.set_editor_property('static_mesh', need(unreal.EditorAssetLibrary.load_asset('/Engine/BasicShapes/Sphere'), 'engine sphere'))
    mesh.set_editor_property('relative_scale3d', unreal.Vector(0.5, 0.2, 0.2))   # 引擎球体直径 100 -> 50x20x20 的长椭球
    mesh.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    mesh.set_editor_property('cast_shadow', False)
    movement = need(tools.add_component(bp, unreal.ProjectileMovementComponent, 'Movement', 'None', 'None'), 'shell movement')
    movement.set_editor_properties({
        'initial_speed': SHELL_SPEED,
        'max_speed': SHELL_SPEED * 2.0,
        'projectile_gravity_scale': 0.3,
        'rotation_follows_velocity': True,
    })

    g = Graph(bp)
    # 开始：不和发射者(Instigator=开炮的那辆坦克)碰撞，否则刚出炮口就撞上自己的炮管。
    begin = g.event('ReceiveBeginPlay')
    ignore = g.call(unreal.PrimitiveComponent, 'IgnoreActorWhenMoving', {
        'self': g.get('Collision'), 'Actor': g.value(unreal.Actor, 'GetInstigator'), 'bShouldIgnore': 'true'})
    g.chain(begin, ignore)
    # 撞到东西：登记命中点和法线 -> 直接执行 Change -> 销毁自己。全部行为都在这个蓝图里，不经过任何脚本。
    hit = g.event('ReceiveHit')
    library = unreal.load_class(None, '/Script/Forever.ForeverChangeLibrary')
    position = g.call(library, 'SetLocalVector', {'name': 'position', 'value': (hit, 'HitLocation')})
    normal = g.call(library, 'SetLocalVector', {'name': 'normal', 'value': (hit, 'HitNormal')})
    apply = g.call(library, 'ApplyChange', {'change': SHELL_HIT_CHANGES})
    destroy = g.call(unreal.Actor, 'K2_DestroyActor')
    g.chain(hit, position, normal, apply, destroy)
    return g.finish()


def make_tank(rig, wheel_class, exhaust_system):
    parent = need(unreal.load_class(None, '/Script/Forever.VehicleElement'), 'VehicleElement class (run this in the main project)')
    bp = need(tools.get_or_create_blueprint(ROOT + '/Actor/BP_TankElement', parent), 'BP_TankElement')

    # ---- 父类组件：骨骼网格、轮子、质量、相机 ----
    mesh_asset = need(unreal.EditorAssetLibrary.load_asset(ROOT + '/Models/SK_T34'), 'SK_T34')
    car_mesh = need(tools.get_inherited_component(bp, 'CarMesh'), 'CarMesh')
    car_mesh.set_editor_property('skeletal_mesh_asset', mesh_asset)

    # 参与物理的只有每侧 5 个负重轮(rig 里每侧序号 1..5)；诱导轮(0)和主动轮(6)悬空，只跟着履带转。
    # 主程序约定 WheelSetups[0..1] 是前轴左右、[2..3] 是后轴左右(AI 用它们算轴距和前轴位置)，所以先放最前和最后一对。
    by_bone = {w['bone']: w for w in rig['wheels']}
    order = ['wheel_l_1', 'wheel_r_1', 'wheel_l_5', 'wheel_r_5', 'wheel_l_2', 'wheel_r_2', 'wheel_l_3', 'wheel_r_3', 'wheel_l_4', 'wheel_r_4']
    setups = []
    for bone in order:
        need(bone in by_bone, 'wheel bone %s in rig.json' % bone)
        setup = unreal.ChaosWheelSetup()
        setup.set_editor_property('wheel_class', wheel_class)
        setup.set_editor_property('bone_name', bone)
        setups.append(setup)
    left = [i for i, bone in enumerate(order) if '_l_' in bone]
    right = [i for i, bone in enumerate(order) if '_r_' in bone]
    movement = need(tools.get_inherited_component(bp, 'VehicleMovement'), 'VehicleMovement')
    movement.set_editor_property('wheel_setups', setups)
    movement.set_editor_property('mass', MASS)
    movement.set_editor_property('chassis_width', 330.0)
    movement.set_editor_property('chassis_height', 210.0)

    boom = need(tools.get_inherited_component(bp, 'CameraBoom'), 'CameraBoom')
    boom.set_editor_property('target_arm_length', 1100.0)
    boom.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, 260.0))

    defaults = cdo(bp)
    # 重心压低到轮轴附近(物理资产的车体盒中心在 z=119)，转向和过坎时不容易翻。
    defaults.set_editor_property('center_of_mass_offset', unreal.Vector(0.0, 0.0, -60.0))
    defaults.set_editor_property('wheel_radius', 0.0)   # 半径在轮子蓝图里

    # ---- 排气烟：Niagara 组件挂在两根排气管口的骨骼上，默认不发射 ----
    for name, bone in (('ExhaustLeft', 'exhaust_l'), ('ExhaustRight', 'exhaust_r')):
        exhaust = need(tools.add_component(bp, unreal.NiagaraComponent, name, 'CarMesh', bone), name)
        exhaust.set_editor_property('asset', exhaust_system)
        exhaust.set_editor_property('auto_activate', False)
        exhaust.set_editor_property('relative_scale3d', unreal.Vector(1.0, 1.0, 1.0))

    # ---- 变量 ----
    def variable(name, kind, default):
        need(tools.add_variable(bp, name, kind, default), 'variable ' + name)
    for name, value in (('MaxSpeed', MAX_SPEED), ('ReverseSpeed', REVERSE_SPEED), ('TurnSpeed', TURN_SPEED), ('DriveGain', DRIVE_GAIN),
                        ('MaxTorque', MAX_TORQUE), ('HighSpeedTurnScale', HIGH_SPEED_TURN_SCALE), ('TurretSpeed', TURRET_SPEED), ('GunSpeed', GUN_SPEED), ('GunPitchOffset', GUN_PITCH_OFFSET),
                        ('GunPitchMin', GUN_PITCH_MIN), ('GunPitchMax', GUN_PITCH_MAX), ('FireInterval', FIRE_INTERVAL),
                        ('ForwardCommand', 0.0), ('TurnCommand', 0.0), ('LeftDistance', 0.0), ('RightDistance', 0.0),
                        ('GunPitch', 0.0), ('FireCooldown', 0.0)):
        variable(name, 'float', '%f' % value)
    variable('bExhaustOn', 'bool', 'false')
    variable('TurretRotation', 'rotator', '')
    variable('LeftWheels', 'int[]', '(%s)' % ','.join(str(i) for i in left))
    variable('RightWheels', 'int[]', '(%s)' % ','.join(str(i) for i in right))

    g = Graph(bp)
    one = '1.000000,1.000000,1.000000'

    # ---- 玩家：WASD。前后 = 两条履带同速，左右 = 两条履带一加一减(静止时就是原地转)。这里只记指令，真正驱动在 Tick 里。 ----
    move = g.event('ControlMove')
    axis = g.call(M, 'BreakVector2D', {'InVec': (move, 'axis')})
    forward = g.value(M, 'SelectFloat', {
        'A': g.mul((axis, 'Y'), g.get('MaxSpeed')), 'B': g.mul((axis, 'Y'), g.get('ReverseSpeed')),
        'bPickA': g.value(M, 'GreaterEqual_DoubleDouble', {'A': (axis, 'Y'), 'B': '0.0'})})
    g.chain(move, g.set('ForwardCommand', forward), g.set('TurnCommand', g.mul((axis, 'X'), g.get('TurnSpeed'))))

    # ---- AI：主程序的 AI 驾驶按汽车的习惯给(油门, 刹车, 转向)：低速时踩刹车=倒车，倒车时方向反打。换算成履带指令。 ----
    drive = g.event('ControlDrive')
    reversing = g.value(M, 'BooleanAND', {
        'A': g.value(M, 'Greater_DoubleDouble', {'A': (drive, 'brake'), 'B': '0.01'}),
        'B': g.value(M, 'LessEqual_DoubleDouble', {'A': g.value(parent, 'GetForwardSpeed'), 'B': '50.0'})})
    ai_forward = g.value(M, 'SelectFloat', {
        'A': g.mul(g.mul((drive, 'brake'), g.get('ReverseSpeed')), '-1.0'),
        'B': g.mul((drive, 'throttle'), g.get('MaxSpeed')), 'bPickA': reversing})
    ai_turn = g.mul(g.mul((drive, 'steer'), g.get('TurnSpeed')), g.value(M, 'SelectFloat', {'A': '-1.0', 'B': '1.0', 'bPickA': reversing}))
    g.chain(drive, g.set('ForwardCommand', ai_forward), g.set('TurnCommand', ai_turn))

    # ---- 空格(和 AI 的手刹)：按下时指令清零，Tick 里两条履带的目标速度都是 0，等于刹住 ----
    brake = g.event('ControlBrake')
    brake_branch = g.branch((brake, 'bPressed'))
    g.chain(brake, brake_branch)
    g.chain((brake_branch, 'then'), g.set('ForwardCommand', '0.0'), g.set('TurnCommand', '0.0'))

    # ---- 左键：冷却到了就给自己的脚本发 "fire"(带炮口骨骼的位置和朝向)，脚本里 spawn_actor 放出炮弹 ----
    primary = g.event('ControlPrimary')
    can_fire = g.value(M, 'BooleanAND', {
        'A': (primary, 'bPressed'), 'B': g.value(M, 'LessEqual_DoubleDouble', {'A': g.get('FireCooldown'), 'B': '0.0'})})
    fire_branch = g.branch(can_fire)
    g.chain(primary, fire_branch)
    g.chain((fire_branch, 'then'), g.set('FireCooldown', g.get('FireInterval')),
            g.call(parent, 'SendVehicleAction', {'action': 'fire', 'socket': 'muzzle'}))

    # ---- 每帧 ----
    tick = g.event('ReceiveTick')
    dt = (tick, 'DeltaSeconds')
    steps = g.sequence(5)
    g.chain(tick, steps)

    # 0) 驱动：有人开(玩家或 AI)时，两组轮子各追自己的目标速度；没人开时指令清零(基类这时会取消扭矩覆盖并驻车)。
    driven = g.branch(g.value(unreal.Pawn, 'IsPawnControlled'))
    g.chain((steps, 'then_0'), driven)

    def drive_side(wheels, target):
        return g.call(parent, 'DriveWheelsAtSpeed', {
            'wheels': g.get(wheels), 'targetSpeed': target, 'gain': g.get('DriveGain'), 'maxTorque': g.get('MaxTorque')})

    def exhaust(name, active):
        return g.call(unreal.ActorComponent, 'SetActive', {'self': g.get(name), 'bNewActive': active, 'bReset': 'false'})
    moving = g.value(M, 'Greater_DoubleDouble', {
        'A': g.add(g.value(M, 'Abs', {'A': g.get('ForwardCommand')}), g.value(M, 'Abs', {'A': g.get('TurnCommand')})), 'B': '1.0'})
    # 转向量随车速收敛：静止时是 TurnCommand 原值(原地转)，全速时乘 HighSpeedTurnScale。
    turn = g.mul(g.get('TurnCommand'), g.value(M, 'MapRangeClamped', {
        'Value': g.value(M, 'Abs', {'A': g.value(parent, 'GetForwardSpeed')}), 'InRangeA': '0.0', 'InRangeB': g.get('MaxSpeed'),
        'OutRangeA': '1.0', 'OutRangeB': g.get('HighSpeedTurnScale')}))
    g.chain((driven, 'then'),
            drive_side('LeftWheels', g.add(g.get('ForwardCommand'), turn)),
            drive_side('RightWheels', g.sub(g.get('ForwardCommand'), turn)))
    g.chain((driven, 'else'), g.set('ForwardCommand', '0.0'), g.set('TurnCommand', '0.0'))

    # 1) 履带：按每侧中间一个负重轮的轮速累计走过的距离；履带板链的相位 = 距离 / (2 * 节距)(同型的板隔一块重复)。
    #    悬空的诱导轮、主动轮不在物理里，按同一段距离反算转角(前进 = 骨骼绕自己的 y 轴负方向转，即 Pitch 为负)。
    def side(distance_name, wheel_index, prefix, idler, sprocket):
        accumulate = g.set(distance_name, g.add(g.get(distance_name), g.mul(g.value(parent, 'GetWheelSpeed', {'wheel': str(wheel_index)}), dt)))
        chain_phase = g.call(parent, 'SetBoneChainPhase', {
            'prefix': prefix, 'phase': g.div(g.get(distance_name), '%f' % (2.0 * TRACK_LINK_PITCH)), 'stride': str(rig.get('track_stride', 2))})
        spins = []
        for bone in (idler, sprocket):
            degrees_per_cm = -57.29578 / by_bone[bone]['radius']
            rotation = g.value(M, 'MakeRotator', {'Roll': '0.0', 'Pitch': g.mul(g.get(distance_name), '%f' % degrees_per_cm), 'Yaw': '0.0'})
            spins.append(g.call(parent, 'SetBoneTransform', {'bone': bone, 'rotation': rotation, 'scale': one}))
        return [accumulate, chain_phase] + spins
    left_steps = side('LeftDistance', order.index('wheel_l_3'), 'track_l_', 'wheel_l_0', 'wheel_l_6')
    right_steps = side('RightDistance', order.index('wheel_r_3'), 'track_r_', 'wheel_r_0', 'wheel_r_6')
    g.chain((steps, 'then_1'), *(left_steps + right_steps))

    # 2) 炮塔以固定角速度追镜头的水平朝向，炮管追镜头的俯仰(加偏移、限幅)。没人开或 AI 开时镜头朝向是 0，炮塔转回正前。
    look = g.call(M, 'BreakRotator', {'InRot': g.value(parent, 'GetLookRotationLocal')})
    turret_target = g.value(M, 'MakeRotator', {'Roll': '0.0', 'Pitch': '0.0', 'Yaw': (look, 'Yaw')})
    set_turret = g.set('TurretRotation', g.value(M, 'RInterpTo_Constant', {
        'Current': g.get('TurretRotation'), 'Target': turret_target, 'DeltaTime': dt, 'InterpSpeed': g.get('TurretSpeed')}))
    apply_turret = g.call(parent, 'SetBoneTransform', {'bone': 'turret', 'rotation': g.get('TurretRotation'), 'scale': one})
    gun_target = g.value(M, 'FClamp', {
        'Value': g.add((look, 'Pitch'), g.get('GunPitchOffset')), 'Min': g.get('GunPitchMin'), 'Max': g.get('GunPitchMax')})
    set_gun = g.set('GunPitch', g.value(M, 'FInterpTo_Constant', {
        'Current': g.get('GunPitch'), 'Target': gun_target, 'DeltaTime': dt, 'InterpSpeed': g.get('GunSpeed')}))
    apply_gun = g.call(parent, 'SetBoneTransform', {
        'bone': 'gun', 'rotation': g.value(M, 'MakeRotator', {'Roll': '0.0', 'Pitch': g.get('GunPitch'), 'Yaw': '0.0'}), 'scale': one})
    g.chain((steps, 'then_2'), set_turret, apply_turret, set_gun, apply_gun)

    # 3) 开炮冷却倒计时
    g.chain((steps, 'then_3'), g.set('FireCooldown', g.sub(g.get('FireCooldown'), dt)))

    # 4) 排气烟：有行驶指令时发射。只在"该不该发射"变了的那一帧开关一次(每帧都调激活的话，粒子系统有可能每帧被重置)。
    changed = g.branch(g.value(M, 'NotEqual_BoolBool', {'A': moving, 'B': g.get('bExhaustOn')}))
    g.chain((steps, 'then_4'), changed)
    g.chain((changed, 'then'), g.set('bExhaustOn', moving), exhaust('ExhaustLeft', g.get('bExhaustOn')), exhaust('ExhaustRight', g.get('bExhaustOn')))

    return g.finish(), left, right


def main():
    need(unreal.ForeverAssetTools.mount_content('/Test/', CONTENT), 'mount ' + CONTENT)
    need(os.path.exists(RIG), 'rig.json (run make_tank_glb.py first): ' + RIG)
    with open(RIG, encoding='utf-8') as handle:
        rig = json.load(handle)

    exhaust_system, explosion_system = make_effects()
    make_explosion(explosion_system)
    wheel_class = make_wheel()
    shell_dump = make_shell()
    tank_dump, left, right = make_tank(rig, wheel_class, exhaust_system)

    for title, dump in (('BP_TankShell', shell_dump), ('BP_TankElement', tank_dump)):
        log('---- %s: %d nodes' % (title, sum(1 for line in dump.splitlines() if line.startswith('['))))
        for line in dump.splitlines():
            log('  ' + line)

    # ---- 回读核对：重新加载生成的类，确认关键设置真的存进去了 ----
    tank = unreal.get_default_object(need(unreal.load_class(None, ROOT + '/Actor/BP_TankElement.BP_TankElement_C'), 'tank class'))
    need(list(tank.get_editor_property('LeftWheels')) == left and list(tank.get_editor_property('RightWheels')) == right, 'wheel groups')
    need(abs(tank.get_editor_property('MaxSpeed') - MAX_SPEED) < 1e-3, 'MaxSpeed default')
    for expected in ('ControlMove', 'ControlDrive', 'ControlBrake', 'ControlPrimary', 'SendVehicleAction', 'DriveWheelsAtSpeed',
                     'SetBoneChainPhase', 'in  bone = turret', 'in  bone = gun', 'in  prefix = track_l_', 'in  socket = muzzle'):
        need(expected in tank_dump, 'tank graph has %r' % expected)
    for expected in ('ApplyChange', 'SetLocalVector', 'in  bShouldIgnore = true', 'in  name = position'):
        need(expected in shell_dump, 'shell graph has %r' % expected)
    log('wheels left %s right %s' % (left, right))
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
