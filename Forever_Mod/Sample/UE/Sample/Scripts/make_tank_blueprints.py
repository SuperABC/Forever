# 生成坦克(vehicle_tank，Sample mod)的全部蓝图和特效资产，放在 /Sample/T-34-85/ 下。可重复跑：已有的蓝图原地更新，事件图清空重建。
#   Effects/NS_Exhaust、NS_ShellFlash、NS_ShellSmoke   从引擎自带的 Niagara 模板 FountainLightweight 各复制一份，再用脚本改发射器参数
#                                           (排气烟 / 爆炸的火光 / 爆炸的烟)
#   Sound/tank_fire、tank_explosion         开炮声和爆炸声：先跑 make_tank_sounds.py 合成 WAV(Saved/TankSound)，这里导入成资产
#   Sound/SA_TankExplosion                  爆炸声的距离衰减设置(爆炸声是 3D 的：离得远声音小；开炮声是 2D 的)
#   Effects/BP_ShellExplosion               爆炸特效 Actor：火光、烟两个 Niagara 组件，都是一瞬间喷出来再慢慢消散，4.5 秒后自毁
#   Actor/BP_TankWheel                      轮子参数(父类 ChaosVehicleWheel)
#   Actor/BP_TankShell                      炮弹 Actor(父类 Actor)：撞到东西 -> ApplyChange(特效+音效+范围伤害) -> 销毁自己
#   Actor/BP_TankElement                    坦克(父类主程序的 VehicleElement)：差速转向、炮塔跟镜头、履带动画、开炮(带后坐力)、
#                                           右键瞄准(镜头移到炮塔顶，屏幕中心出准星)、C 键自由环视(炮塔不跟镜头)、排气烟
#   UI/WBP_TankHud                          HUD(父类主程序的 ModWidget)：右上角显示车速。填在坦克蓝图的 hudWidgetClass 里，玩家上车自动显示
#   UI/WBP_TankCrosshair                    准星：屏幕正中心，右键瞄准时坦克蓝图显示/关掉它
#   (车灯)                                  坦克蓝图里的 Lamps 灯罩组件 + 两盏 SpotLight + SetLightBrightness 事件；灯罩网格 Model/Mesh/SM_Tank_Medium_Lamps
#                                           由主工程的 Tools/Internal/Props(fam_tank.py 建模、import_props.py 导入)提供
# 节点图和界面蓝图靠主工程的编辑器模块 ForeverTools 的 unreal.ForeverBlueprintTools / ForeverWidgetTools 生成(见 Forever_UE/Source/ForeverTools/ForeverTools.md)。
# 设计、可调参数、已知限制见 Forever_Mod/Sample/Cpp/Sample/vehicle_tank.md；骨骼和轮子位置来自 Saved/TankRig/rig.json(make_tank_glb.py 写的)。
#
# 在**主工程**的编辑器里跑(要用主工程的类和 ForeverTools 模块；Sample 的迷你工程里只有预编译的 Forever 模块，没有这些工具)。
# 脚本自己把 Sample 插件的内容目录挂成 /Sample，生成的资产直接存进 Sample 的插件目录。主工程和迷你工程的编辑器都要关着：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 之后跑迷你工程的 pak.bat，打包版的游戏才用得上。
# 日志前缀 TANKBP，最后一行 "done ok" 才算成功。
import json
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Sample', 'Content')).replace('\\', '/')
ROOT = '/Sample/T-34-85'
RIG = os.environ.get('TANK_RIG', '') or os.path.normpath(os.path.join(HERE, '..', 'Saved', 'TankRig', 'rig.json'))   # Tools/Internal/Props/fam_tank.py 生成 glb 时一起写的 rig.json
SOUND_DIR = os.path.normpath(os.path.join(HERE, '..', 'Saved', 'TankSound'))
tools = unreal.ForeverBlueprintTools
wtools = unreal.ForeverWidgetTools
asset_tools = unreal.ForeverAssetTools
M = unreal.MathLibrary

# ---- 可调参数(蓝图变量的默认值；之后在编辑器里改蓝图的变量也行，但重新跑本脚本会改回这里的值) ----
MASS = 20000.0             # 千克。真车 32 吨，取小一些，免得把别的车撞飞得太夸张
MAX_SPEED = 900.0          # 前进最高速度，厘米/秒(约 32 公里/小时)
REVERSE_SPEED = 350.0      # 倒车最高速度
TURN_SPEED = 220.0         # 转向时两条履带各加减的速度；原地转的角速度约 = 2*TURN_SPEED/履带间距(262) 弧度/秒
HIGH_SPEED_TURN_SCALE = 0.3  # 车速到最高速度时转向量乘的系数(中间线性过渡)：全速时还按原地转的力度拧会甩尾打转
TURN_TORQUE_SHARE = 0.55   # 全速前进指令下，每个轮子的扭矩上限里最多分给转向的比例(原地转时是 1)；越大起步时越先顾转向、加速越慢
DRIVE_GAIN = 80.0          # 每个轮子：扭矩 = 增益 * (目标速度 - 当前轮速)，牛·米 每 厘米/秒
MAX_TORQUE = 14000.0       # 每个轮子的扭矩上限，牛·米。转向(两侧一加一减)能用满它
ACCEL_TORQUE = 2100.0      # 加速时每个轮子的扭矩上限(两侧同向的那部分)：决定起步快慢，越小越"肉"。平地加速度(厘米/秒²)约 = 值 / 10.2，
                           # 2100 即约 2 米/秒²，0 到最高速约 4.5 秒(2026-12-10 实测：3500 时 2.4 秒到九成最高速，和算的一致)
BRAKE_TORQUE = 4600.0      # 减速时每个轮子的扭矩上限(同向部分和行驶方向相反时)：决定松开油门/反向时多久停住。4600 即约 4.5 米/秒²，
                           # 全速松油门约 2 秒、9 米停住(实测 7000 时 1.3 秒、4 米)
SLOPE_TORQUE = 5800.0      # 上坡补偿：往坡上使劲时，加速/刹车上限各加 这个值 * sin(坡角)。
                           # 顶住重力沿坡面的分力每个轮子要 10000 * sin(坡角)(= 总质量 21250 千克 * 9.8 * 轮半径 0.48 米 / 10 个轮子)，
                           # 只补其中一部分：坡越陡剩给加速的越少，最陡爬得上 asin(2100 / (10000 - 5800)) = 30 度(T-34 实车约 30~35 度)。
                           # 10 度坡上加速度约平地的 65%，20 度约 30%。原来补 10000(全补)时多陡的坡都和平地一样快，用户反映不合理(2026-12-10)
TURRET_SPEED = 30.0        # 炮塔转动角速度，度/秒
GUN_SPEED = 15.0           # 炮管俯仰角速度，度/秒
GUN_PITCH_OFFSET = 8.0     # 镜头一般俯视车身，炮管仰角 = 镜头俯仰 + 这个值，再限幅
GUN_PITCH_MIN = -5.0
GUN_PITCH_MAX = 20.0
FIRE_INTERVAL = 1.5        # 两炮之间的间隔，秒(2026-12-10 用户要求从 3 调小)
RECOIL_SPEED = 380.0       # 开炮时车体得到的反向速度变化，厘米/秒(和炮口朝向相反；与质量无关)。2026-12-10 用户要求调大(原 140)
RECOIL_TIME = 0.5          # 开炮后这么多秒内履带的驱动/制动扭矩上限乘 RECOIL_TORQUE_SCALE：不然定速控制会立刻把后坐顶回去，车纹丝不动
RECOIL_TORQUE_SCALE = 0.08
# 水上(2026-12-10)。浮力是主程序的通用水体受力(AVehicleElement 的 Water 参数，见 VehicleElement.md"水体受力")：
# 车身包围盒底面 5 个点各代表一根和包围盒一样高的竖柱，全没入时浮力 = 重力 * WATER_BUOYANCY，所以平衡时吃水 = 包围盒高 / WATER_BUOYANCY。
# 坦克的包围盒连炮塔顶约 3 米高，4 倍时吃水约 0.75 米：履带和车体下半截在水里。炮管让包围盒往前多出一截，浮心在重心前面，
# 所以浮着时车头略翘；倍数越大翘得越少(2026-12-10 实测 3.2 倍时车头翘 5 度、后甲板快没到水里)。
WATER_BUOYANCY = 4.0
WATER_LINEAR_DRAG = 0.4    # 水阻(主程序默认 1.0 / 0.001，坦克在水上本来就慢，阻力调小免得推不动)
WATER_QUAD_DRAG = 0.0005
# 水上推进(坦克蓝图自己做，入水程度超过 WATER_DRIVE_IMMERSION 时生效)：履带在水里划不动，直接给车体加水平推力和偏航力矩，
# 按"目标速度/目标转速 - 当前值"的比例控制并限幅。目标：前进指令按比例缩到 WATER_SPEED，转向指令满时 WATER_TURN_RATE 度/秒。
WATER_DRIVE_IMMERSION = 0.1
WATER_SPEED = 300.0        # 水上最高速度，厘米/秒(约 11 公里/小时)
WATER_THRUST_GAIN = 2.0    # 1/秒
WATER_MAX_ACCEL = 120.0    # 厘米/秒²
WATER_TURN_RATE = 25.0     # 度/秒
WATER_TURN_GAIN = 3.0      # 1/秒
WATER_MAX_TURN_ACCEL = 60.0  # 度/秒²
CAMERA_ARM = 1100.0        # 平时相机离车的距离
CAMERA_HEIGHT = 260.0      # 平时相机臂根部离车体原点的高度
FIRST_PERSON_OFFSET = (5.0, 0.0, 100.0)   # 第一视角相机离驾驶员座位骨骼 seat_driver 的偏移(车体坐标)
AIM_POSITION = (20.0, 0.0, 300.0)   # 右键瞄准时相机的位置(车体坐标)：炮塔转轴正上方、炮塔顶上面一点，相机臂长收到 0
AIM_SPEED = 8.0            # 瞄准镜头切换的快慢(越大越快)
# 爆炸声的距离衰减(引擎 FSoundAttenuationSettings 的文本写法)：离爆心 20 米内原音量，之后按"自然声音"模型衰减，
# 再远 400 米处降到 -50 分贝(基本听不见)。大致是：70 米处约一半响度，120 米处约四分之一。
EXPLOSION_ATTENUATION = ('(bAttenuate=True,bSpatialize=True,DistanceAlgorithm=NaturalSound,AttenuationShape=Sphere,'
                         'dBAttenuationAtMax=-50.0,AttenuationShapeExtents=(X=2000.0,Y=0.0,Z=0.0),FalloffDistance=40000.0)')
TRACK_LINK_PITCH = 17.2    # 履带板节距，厘米(72 块一圈)
WHEEL_RADIUS = 48.0        # 负重轮的物理半径：轮心离地高度(模型轮子半径 43.9 + 履带板厚度)，这样履带底面正好贴地
SHELL_SPEED = 8000.0       # 炮弹蓝图自己的默认初速度(脚本里 spawn_actor 的 speed 会覆盖)
# 车灯(主程序在夜里、车在用时调 SetLightBrightness，见 Forever_UE/Source/Forever/Element/VehicleElement.md "车灯")：
# 灯罩网格是单独建的一件，由主工程的 Forever_UE/Tools/Internal/Props(fam_tank.py 建模、import_props.py 导入)提供；
# 真实光源两盏，放在两个大灯玻璃前面一点，朝前稍微往下照；远处运动学(bKinematic)时不开。
LAMP_MESH = '/Sample/Model/Mesh/SM_Tank_Medium_Lamps'
HEADLIGHTS = (('HeadLightL', (272.0, -80.0, 132.0)), ('HeadLightR', (272.0, 80.0, 132.0)))   # 车体坐标，厘米(车头 +X、右 +Y)
HEADLIGHT_PITCH = -6.0
HEADLIGHT_INTENSITY = 3000.0   # 坎德拉
HEADLIGHT_RADIUS = 3000.0      # 衰减半径，厘米

# 炮弹命中后直接执行的 Change(写法同 .script 的 "changes")：特效和音效都是 Sample 自己的资产。
SHELL_HIT_CHANGES = (
    '[ { "type": "spawn_effect", "effect": "\\"' + ROOT + '/Effects/BP_ShellExplosion\\"", "position": "$$local.position", "normal": "$$local.normal" },'
    ' { "type": "sound_effect", "sound": "\\"' + ROOT + '/Sound/tank_explosion\\"", "position": "$$local.position" },'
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

    def prop_get(self, owner, name, target):
        """读别的对象(一般是组件)的属性，返回值引脚。target 是那个对象的引脚。"""
        node = need(tools.add_property_get(self.bp, owner, name), 'property get ' + name)
        self._apply(node, {'self': target})
        return (node, name)

    def prop_set(self, owner, name, target, value):
        node = need(tools.add_property_set(self.bp, owner, name), 'property set ' + name)
        self._apply(node, {'self': target, name: value})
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


def spawn_burst(count):
    """第 0 秒一次喷出 count 个粒子。"""
    return '((Type=Burst,SpawnTime=0.0,Amount=(Min=%d,Max=%d)))' % (count, count)


def once(duration):
    """发射器只跑一轮(不循环)，这一轮长 duration 秒；粒子按各自的寿命自然消失。"""
    return '(LoopBehavior=Once,LoopDuration=(Min=%f,Max=%f,Mode=UniformConstant,ChannelConstantsAndRanges=(%f)))' % (duration, duration, duration)


def size_curve(start, end, samples=8):
    """粒子大小随寿命从 start 倍变到 end 倍(先快后慢)。Values 是运行时用的查找表，ChannelCurves 是编辑器界面里的曲线，两边都写。"""
    values = [start + (end - start) * (1.0 - (1.0 - k / (samples - 1.0)) ** 2) for k in range(samples)]
    lut = ','.join('(X=%f,Y=%f)' % (v, v) for v in values)
    keys = ','.join('(Time=%f,Value=%f)' % (k / (samples - 1.0), v) for k, v in enumerate(values))
    return '(Values=(%s),ValuesTimeRange=(X=0.0,Y=1.0),Mode=UniformCurve,ChannelCurves=((Keys=(%s))))' % (lut, keys)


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
    # 爆炸：火光和烟各一个系统，都是"一瞬间全喷出来、然后慢慢消散"——发射器只在第 0 秒爆发一次(Burst)、不循环(Once)；
    # 消散靠模板自带的"透明度随寿命降到 0"(ScaleColor)。颜色值就是亮度，火光要盖过场景曝光得给到上万。
    flash = copy_niagara('FountainLightweight', 'NS_ShellFlash')
    tune_niagara(flash, [
        ('NiagaraStatelessEmitter', 'EmitterState', once(1.0)),
        ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_burst(30)),
        ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(0.25, 0.6)),
        ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(140.0, 300.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(80000.0, 30000.0, 4000.0, 1.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(60.0, 450.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '90.0'),
        ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, 0.0)),
        ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(3.0)),
    ])
    # 烟：暗、大、慢，喷出来之后一边变大一边往上飘，两三秒淡完。
    smoke = copy_niagara('FountainLightweight', 'NS_ShellSmoke')
    tune_niagara(smoke, [
        ('NiagaraStatelessEmitter', 'EmitterState', once(1.0)),
        ('NiagaraStatelessEmitter', 'SpawnInfos', spawn_burst(24)),
        ('NiagaraStatelessModule_InitializeParticle', 'LifetimeDistribution', range_float(2.2, 3.6)),
        ('NiagaraStatelessModule_InitializeParticle', 'SpriteSizeDistribution', sprite_size(150.0, 280.0)),
        ('NiagaraStatelessModule_InitializeParticle', 'ColorDistribution', constant_color(25.0, 24.0, 22.0, 0.8)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeVelocityDistribution', range_float(80.0, 420.0)),
        ('NiagaraStatelessModule_AddVelocity', 'ConeAngle', '80.0'),
        ('NiagaraStatelessModule_GravityForce', 'GravityDistribution', constant_vector(0.0, 0.0, 35.0)),
        ('NiagaraStatelessModule_Drag', 'DragDistribution', constant_float(1.6)),
        ('NiagaraStatelessModule_ScaleSpriteSize', 'ScaleDistribution', size_curve(0.6, 2.2)),
        ('NiagaraStatelessModule_ScaleSpriteSize', 'bModuleEnabled', 'True'),
    ])
    for system in (flash, smoke):
        for line in asset_tools.dump_subobject(system, [e for e in asset_tools.list_subobjects(system, 'NiagaraStatelessEmitter')
                                                         if e.endswith('(NiagaraStatelessEmitter)')][0].rsplit(' (', 1)[0]):
            if line.startswith(('SpawnInfos=', 'EmitterState=')):
                log('%s %s' % (system.get_name(), line[:230]))
    return exhaust, flash, smoke


def import_sounds():
    """把 make_tank_sounds.py 合成的 WAV 导入成 /Sample/T-34-85/Sound/<名字>。WAV 不在(没跑合成脚本)而资产已经有了就沿用资产。"""
    tasks = []
    for name in ('tank_fire', 'tank_explosion'):
        source = os.path.join(SOUND_DIR, name + '.wav')
        if not os.path.exists(source):
            need(unreal.EditorAssetLibrary.does_asset_exist(ROOT + '/Sound/' + name), 'no %s and no imported asset: run make_tank_sounds.py first' % source)
            continue
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', source)
        task.set_editor_property('destination_path', ROOT + '/Sound')
        task.set_editor_property('destination_name', name)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('automated', True)
        task.set_editor_property('save', True)
        tasks.append(task)
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    # 爆炸声是 3D 的：给它配一份衰减设置(资产自己的属性)。脚本里的 sound_effect 是在指定位置播放，音效资产带了衰减设置，
    # 引擎才按听者(相机)到声源的距离衰减并做左右声道定位；不带的就是 2D，多远都一样响(开炮声就留成 2D：声源就是玩家自己的车)。
    attenuation_path = ROOT + '/Sound/SA_TankExplosion'
    if unreal.EditorAssetLibrary.does_asset_exist(attenuation_path):
        attenuation = unreal.EditorAssetLibrary.load_asset(attenuation_path)
    else:
        attenuation = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            'SA_TankExplosion', ROOT + '/Sound', unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    need(attenuation, 'attenuation asset')
    need(asset_tools.set_subobject_property(attenuation, 'SA_TankExplosion', 'Attenuation', EXPLOSION_ATTENUATION), 'attenuation settings')
    unreal.EditorAssetLibrary.save_asset(attenuation_path, only_if_is_dirty=False)
    for name in ('tank_fire', 'tank_explosion'):
        wave = need(unreal.EditorAssetLibrary.load_asset(ROOT + '/Sound/' + name), 'sound asset ' + name)
        wave.set_editor_property('attenuation_settings', attenuation if name == 'tank_explosion' else None)
        unreal.EditorAssetLibrary.save_asset(ROOT + '/Sound/' + name, only_if_is_dirty=False)
        log('sound %s: %.2fs, attenuation %s' % (name, wave.get_editor_property('duration'), wave.get_editor_property('attenuation_settings')))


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


def make_explosion(flash_system, smoke_system):
    bp = need(tools.get_or_create_blueprint(ROOT + '/Effects/BP_ShellExplosion', unreal.Actor), 'BP_ShellExplosion')
    flash = need(tools.add_component(bp, unreal.NiagaraComponent, 'Explosion', 'None', 'None'), 'flash component')
    flash.set_editor_property('asset', flash_system)
    flash.set_editor_property('auto_activate', True)
    smoke = need(tools.add_component(bp, unreal.NiagaraComponent, 'Smoke', 'Explosion', 'None'), 'smoke component')
    smoke.set_editor_property('asset', smoke_system)
    smoke.set_editor_property('auto_activate', True)
    cdo(bp).set_editor_property('initial_life_span', 4.5)   # 烟最长 3.6 秒淡完，之后 Actor 自毁
    save_plain(bp)
    # 上一版的爆炸系统(持续喷射的那个)不再有人引用
    if unreal.EditorAssetLibrary.does_asset_exist(ROOT + '/Effects/NS_ShellBurst'):
        unreal.EditorAssetLibrary.delete_asset(ROOT + '/Effects/NS_ShellBurst')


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


def class_path(blueprint_class):
    """蓝图生成类的完整路径(给类引脚当默认值用)。"""
    return blueprint_class.get_path_name()


def canvas_slot(widget, anchor, alignment, position, size=None):
    """放在画布面板里的控件的布局：anchor/alignment 是 0..1 的 (x, y)，position 是相对锚点的像素偏移，size 不给就按内容大小。"""
    slot = need(widget.get_editor_property('slot'), 'canvas slot of ' + widget.get_name())
    slot.set_anchors(unreal.Anchors(unreal.Vector2D(*anchor), unreal.Vector2D(*anchor)))
    slot.set_alignment(unreal.Vector2D(*alignment))
    slot.set_position(unreal.Vector2D(*position))
    if size:
        slot.set_auto_size(False)
        slot.set_size(unreal.Vector2D(*size))
    else:
        slot.set_auto_size(True)


def text_block(bp, name, parent, text, size, color=(1.0, 1.0, 1.0, 1.0), shadow=True):
    block = need(wtools.add_widget(bp, unreal.TextBlock, name, parent), name)
    block.set_editor_property('text', text)
    font = block.get_editor_property('font')
    font.set_editor_property('size', size)
    block.set_editor_property('font', font)
    block.set_editor_property('color_and_opacity', unreal.SlateColor(unreal.LinearColor(*color)))
    if shadow:
        block.set_editor_property('shadow_offset', unreal.Vector2D(2.0, 2.0))
        block.set_editor_property('shadow_color_and_opacity', unreal.LinearColor(0.0, 0.0, 0.0, 0.8))
    return block


def widget_blueprint(name):
    """取/建一个界面蓝图(父类是主程序的 UModWidget)，清空控件树，放一个铺满屏幕、自己不挡鼠标的画布当根。"""
    parent = need(unreal.load_class(None, '/Script/Forever.ModWidget'), 'ModWidget class (run this in the main project)')
    bp = need(wtools.get_or_create_widget_blueprint(ROOT + '/UI/' + name, parent), name)
    wtools.clear_widgets(bp)
    root = need(wtools.add_widget(bp, unreal.CanvasPanel, 'Root', 'None'), name + ' root')
    root.set_editor_property('visibility', unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    return bp, parent


def make_widgets():
    """坦克的两个界面：HUD(右上角车速)、准星(屏幕中心)。返回 {名字: 生成类}。"""
    S = unreal.StringLibrary

    # ---- HUD：右上角一行"NN km/h"。每帧取所有者(那辆坦克)的速度大小，厘米/秒 * 0.036 = 公里/小时。
    hud, parent = widget_blueprint('WBP_TankHud')
    speed_text = text_block(hud, 'SpeedText', 'Root', '0 km/h', 28)
    speed_text.set_editor_property('justification', unreal.TextJustify.RIGHT)
    canvas_slot(speed_text, (1.0, 0.0), (1.0, 0.0), (-48.0, 40.0))
    g = Graph(hud)
    tick = g.event('Tick')
    owner = g.value(parent, 'GetOwnerActor')
    has_owner = g.branch(g.value(unreal.SystemLibrary, 'IsValid', {'Object': owner}))
    kmh = g.value(M, 'Round', {'A': g.mul(g.value(M, 'VSize', {'A': g.value(unreal.Actor, 'GetVelocity', {'self': owner})}), '0.036')})
    label = g.value(unreal.TextLibrary, 'Conv_StringToText', {
        'InString': g.value(S, 'Concat_StrStr', {'A': g.value(S, 'Conv_IntToString', {'InInt': kmh}), 'B': ' km/h'})})
    g.chain(tick, has_owner)
    g.chain((has_owner, 'then'), g.call(unreal.TextBlock, 'SetText', {'self': g.get('SpeedText'), 'InText': label}))
    hud_dump = g.finish()

    # ---- 准星：屏幕正中心，四段短线中间留空，再加一个中心点。没有任何逻辑，显示/关掉由坦克蓝图管。
    crosshair, _ = widget_blueprint('WBP_TankCrosshair')
    for name, position, size in (('Left', (-13.0, 0.0), (14.0, 2.0)), ('Right', (13.0, 0.0), (14.0, 2.0)),
                                 ('Up', (0.0, -13.0), (2.0, 14.0)), ('Down', (0.0, 13.0), (2.0, 14.0)), ('Dot', (0.0, 0.0), (2.0, 2.0))):
        line = need(wtools.add_widget(crosshair, unreal.Image, name, 'Root'), 'crosshair ' + name)
        line.set_editor_property('color_and_opacity', unreal.LinearColor(1.0, 1.0, 1.0, 0.9))
        canvas_slot(line, (0.5, 0.5), (0.5, 0.5), position, size)
    Graph(crosshair).finish()

    widgets = {}
    for key, bp in (('hud', hud), ('crosshair', crosshair)):
        widgets[key] = need(bp.generated_class(), key + ' class')
    return widgets, hud_dump


def make_tank(rig, wheel_class, exhaust_system, widgets):
    parent = need(unreal.load_class(None, '/Script/Forever.VehicleElement'), 'VehicleElement class (run this in the main project)')
    bp = need(tools.get_or_create_blueprint(ROOT + '/Actor/BP_TankElement', parent), 'BP_TankElement')

    # ---- 父类组件：骨骼网格、轮子、质量、相机 ----
    mesh_asset = need(unreal.EditorAssetLibrary.load_asset('/Sample/Model/Mesh/SKM_Tank_Medium'), 'SKM_Tank_Medium (import_props.py + import_rigs.py, PROPS_PROJECT=sample)')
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
    movement.set_editor_property('chassis_width', 320.0)
    movement.set_editor_property('chassis_height', 210.0)

    boom = need(tools.get_inherited_component(bp, 'CameraBoom'), 'CameraBoom')
    boom.set_editor_property('target_arm_length', CAMERA_ARM)
    boom.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, CAMERA_HEIGHT))

    defaults = cdo(bp)
    # 重心压低到轮轴附近并挪到负重轮组的中间(物理资产的车体盒中心在 x=-11、z=96，负重轮中心在 x=+8)，转向和过坎时不容易翻。
    defaults.set_editor_property('center_of_mass_offset', unreal.Vector(19.0, 0.0, -37.0))
    defaults.set_editor_property('wheel_radius', 0.0)   # 半径在轮子蓝图里
    # 驾驶第一视角(主程序 AVehicleElement::firstPersonSocket/firstPersonOffset)：驾驶员座位骨骼往上 1 米，
    # 车体没有内饰，眼睛在车体顶上、驾驶员舱盖的位置(探出头开)。第一视角时右键瞄准只显示准星，镜头不动(相机不在弹簧臂上)。
    defaults.set_editor_property('first_person_socket', 'seat_driver')
    defaults.set_editor_property('first_person_offset', unreal.Vector(FIRST_PERSON_OFFSET[0], FIRST_PERSON_OFFSET[1], FIRST_PERSON_OFFSET[2]))
    # 浮力和水阻(主程序通用水体受力的参数)
    defaults.set_editor_property('water_buoyancy_ratio', WATER_BUOYANCY)
    defaults.set_editor_property('water_linear_drag', WATER_LINEAR_DRAG)
    defaults.set_editor_property('water_quad_drag', WATER_QUAD_DRAG)
    # HUD：玩家开上这辆车时主程序自动显示，下车自动关(AVehicleElement::hudWidgetClass)。
    defaults.set_editor_property('hud_widget_class', widgets['hud'])

    # ---- 排气烟：Niagara 组件挂在两根排气管口的骨骼上，默认不发射 ----
    for name, bone in (('ExhaustLeft', 'exhaust_l'), ('ExhaustRight', 'exhaust_r')):
        exhaust = need(tools.add_component(bp, unreal.NiagaraComponent, name, 'CarMesh', bone), name)
        exhaust.set_editor_property('asset', exhaust_system)
        exhaust.set_editor_property('auto_activate', False)
        exhaust.set_editor_property('relative_scale3d', unreal.Vector(1.0, 1.0, 1.0))

    # ---- 车灯：灯罩(静态网格，自发光读自定义图元数据第 0 位)和一盏前大灯(默认隐藏、不投影) ----
    lamps = need(tools.add_component(bp, unreal.StaticMeshComponent, 'Lamps', 'CarMesh', 'None'), 'Lamps component')
    lamps.set_editor_property('static_mesh', need(unreal.EditorAssetLibrary.load_asset(LAMP_MESH), LAMP_MESH + ' (run set_vehicle_lights.py in the main project first)'))
    lamps.set_editor_property('cast_shadow', False)
    lamps.set_collision_profile_name('NoCollision')
    lamps.set_editor_property('can_ever_affect_navigation', False)
    for name, location in HEADLIGHTS:
        headlight = need(tools.add_component(bp, unreal.SpotLightComponent, name, 'CarMesh', 'None'), name + ' component')
        headlight.set_editor_property('relative_location', unreal.Vector(*location))
        headlight.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=HEADLIGHT_PITCH, yaw=0.0))
        headlight.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
        headlight.set_editor_property('intensity', HEADLIGHT_INTENSITY)
        headlight.set_editor_property('attenuation_radius', HEADLIGHT_RADIUS)
        headlight.set_editor_property('inner_cone_angle', 15.0)
        headlight.set_editor_property('outer_cone_angle', 35.0)
        headlight.set_editor_property('light_color', unreal.Color(255, 240, 215, 255))
        headlight.set_editor_property('cast_shadows', False)
        headlight.set_editor_property('visible', False)

    # ---- 变量 ----
    def variable(name, kind, default):
        need(tools.add_variable(bp, name, kind, default), 'variable ' + name)
    for name, value in (('MaxSpeed', MAX_SPEED), ('ReverseSpeed', REVERSE_SPEED), ('TurnSpeed', TURN_SPEED), ('DriveGain', DRIVE_GAIN),
                        ('MaxTorque', MAX_TORQUE), ('AccelTorque', ACCEL_TORQUE), ('BrakeTorque', BRAKE_TORQUE), ('SlopeTorque', SLOPE_TORQUE), ('HighSpeedTurnScale', HIGH_SPEED_TURN_SCALE), ('TurnTorqueShare', TURN_TORQUE_SHARE), ('TurretSpeed', TURRET_SPEED), ('GunSpeed', GUN_SPEED), ('GunPitchOffset', GUN_PITCH_OFFSET),
                        ('GunPitchMin', GUN_PITCH_MIN), ('GunPitchMax', GUN_PITCH_MAX), ('FireInterval', FIRE_INTERVAL),
                        ('ForwardCommand', 0.0), ('TurnCommand', 0.0), ('LeftDistance', 0.0), ('RightDistance', 0.0),
                        ('GunPitch', 0.0), ('FireCooldown', 0.0)):
        variable(name, 'float', '%f' % value)
    variable('bExhaustOn', 'bool', 'false')
    variable('bAiming', 'bool', 'false')
    variable('bFreeLook', 'bool', 'false')
    for name, value in (('WaterDriveImmersion', WATER_DRIVE_IMMERSION), ('WaterSpeed', WATER_SPEED), ('WaterThrustGain', WATER_THRUST_GAIN),
                        ('WaterMaxAccel', WATER_MAX_ACCEL), ('WaterTurnRate', WATER_TURN_RATE), ('WaterTurnGain', WATER_TURN_GAIN),
                        ('WaterMaxTurnAccel', WATER_MAX_TURN_ACCEL)):
        variable(name, 'float', '%f' % value)
    for name, value in (('RecoilSpeed', RECOIL_SPEED), ('RecoilTime', RECOIL_TIME), ('RecoilTorqueScale', RECOIL_TORQUE_SCALE), ('RecoilTimer', 0.0), ('AimAlpha', 0.0), ('AimSpeed', AIM_SPEED), ('CameraArm', CAMERA_ARM)):
        variable(name, 'float', '%f' % value)
    variable('CameraPosition', 'vector', '0.000000,0.000000,%f' % CAMERA_HEIGHT)
    variable('AimPosition', 'vector', '%f,%f,%f' % AIM_POSITION)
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
    # 后坐力：在车体当前速度上叠加一个和炮口朝向相反的速度(与质量无关)。向前开炮=减速，向后开炮=加速，停着开炮=往后挫一下。
    # 用 SetPhysicsLinearVelocity(叠加) 而不是 AddImpulse：实测 AddImpulse 对停着休眠的载具不起作用(先唤醒也不行)。
    muzzle_forward = g.value(M, 'GetForwardVector', {
        'InRot': g.value(unreal.SceneComponent, 'GetSocketRotation', {'self': g.get('carMesh'), 'InSocketName': 'muzzle'})})
    recoil = g.call(unreal.PrimitiveComponent, 'SetPhysicsLinearVelocity', {
        'self': g.get('carMesh'), 'NewVel': g.value(M, 'Multiply_VectorFloat', {'A': muzzle_forward, 'B': g.mul(g.get('RecoilSpeed'), '-1.0')}),
        'bAddToCurrent': 'true'})
    # 停着不动的车处于物理休眠，直接加冲量会被吞掉，所以先唤醒；再记一个倒计时，Tick 里据此暂时放松履带的扭矩。
    wake = g.call(unreal.PrimitiveComponent, 'WakeAllRigidBodies', {'self': g.get('carMesh')})
    g.chain((fire_branch, 'then'), g.set('FireCooldown', g.get('FireInterval')),
            g.call(parent, 'SendVehicleAction', {'action': 'fire', 'socket': 'muzzle'}), wake, recoil,
            g.set('RecoilTimer', g.get('RecoilTime')))

    # ---- 右键：按住瞄准。这里只记状态，镜头在 Tick 里平滑切换 ----
    #      准星(屏幕正中心)跟着显示/关掉；下车时主程序会把这辆车打开的界面全部关掉，不用自己收尾。
    secondary = g.event('ControlSecondary')
    aim_branch = g.branch((secondary, 'bPressed'))
    g.chain(secondary, g.set('bAiming', (secondary, 'bPressed')), aim_branch)
    g.chain((aim_branch, 'then'), g.call(unreal.ModWidgetLibrary, 'ShowWidget', {'widgetClass': class_path(widgets['crosshair']), 'bModal': 'false'}))
    g.chain((aim_branch, 'else'), g.call(unreal.ModWidgetLibrary, 'HideWidget', {'widgetClass': class_path(widgets['crosshair'])}))

    # ---- C 键：按住自由环视。炮塔和炮管停在当前方向、不跟镜头(Tick 里把追踪的目标换成当前值)，松开后再慢慢转回镜头方向。
    free_look = g.event('ControlFreeLook')
    g.chain(free_look, g.set('bFreeLook', (free_look, 'bPressed')))

    # ---- 每帧 ----
    tick = g.event('ReceiveTick')
    dt = (tick, 'DeltaSeconds')
    steps = g.sequence(6)
    g.chain(tick, steps)

    # 0) 驱动：有人开(玩家或 AI)时按下面的扭矩分配驱动两组轮子；没人开时指令清零(基类这时会取消扭矩覆盖并驻车)。
    driven = g.branch(g.value(unreal.Pawn, 'IsPawnControlled'))
    g.chain((steps, 'then_0'), driven)

    # 后坐期间(RecoilTimer > 0)扭矩上限打折，让车体顺着后坐力动一下；之后恢复，定速控制把车速拉回指令值。
    torque_limit = g.mul(g.get('MaxTorque'), g.value(M, 'SelectFloat', {
        'A': g.get('RecoilTorqueScale'), 'B': '1.0', 'bPickA': g.value(M, 'Greater_DoubleDouble', {'A': g.get('RecoilTimer'), 'B': '0.0'})}))

    # 把"这一侧每个轮子要 torque 这么大的扭矩"交给 DriveWheelsAtSpeed。它对每个轮子各按自己的轮速算
    # 增益 * (目标速度 - 轮速)，再截到 ±maxTorque，所以：maxTorque 传 |torque|，目标速度取"参考轮速 + 4 倍的 torque/增益"——
    # 算出来的值远超上限，每个轮子都被截到正好 torque(除非它比参考轮快出 3*|torque|/增益 以上，那是空转，扭矩自动减小)。
    # 目标速度不加倍的话，轮子之间转速稍有不同总扭矩就偏小：实测起步和刹车的头半秒都发软，刹车时参考轮一打滑还会突然刹死。
    # 扭矩很小(车停着、没指令)时不加倍：目标速度贴着轮速，主程序据此认为"没人要车动"，允许物理休眠。
    def drive_side(wheels, speed, torque):
        size = g.value(M, 'Abs', {'A': torque})
        boost = g.value(M, 'SelectFloat', {'A': '4.0', 'B': '1.0', 'bPickA': g.value(M, 'Greater_DoubleDouble', {'A': size, 'B': '300.0'})})
        return g.call(parent, 'DriveWheelsAtSpeed', {
            'wheels': g.get(wheels), 'targetSpeed': g.add(speed, g.div(g.mul(torque, boost), g.get('DriveGain'))), 'gain': g.get('DriveGain'),
            'maxTorque': size})

    def exhaust(name, active):
        return g.call(unreal.ActorComponent, 'SetActive', {'self': g.get(name), 'bNewActive': active, 'bReset': 'false'})
    moving = g.value(M, 'Greater_DoubleDouble', {
        'A': g.add(g.value(M, 'Abs', {'A': g.get('ForwardCommand')}), g.value(M, 'Abs', {'A': g.get('TurnCommand')})), 'B': '1.0'})
    # 转向量随车速收敛：静止时是 TurnCommand 原值(原地转)，全速时乘 HighSpeedTurnScale。
    turn = g.mul(g.get('TurnCommand'), g.value(M, 'MapRangeClamped', {
        'Value': g.value(M, 'Abs', {'A': g.value(parent, 'GetForwardSpeed')}), 'InRangeA': '0.0', 'InRangeB': g.get('MaxSpeed'),
        'OutRangeA': '1.0', 'OutRangeB': g.get('HighSpeedTurnScale')}))
    # 扭矩分配。不能直接把"前进±转向"当两侧的目标速度交给定速控制：起步加速或刹车时两侧的速度差得远，两条履带都顶在扭矩上限上，
    # 力矩一样大，转向要的"一快一慢"就被抹平了——车在加速到接近目标速度之前完全不转(2026-12-10 实测：静止起步同时打方向，
    # 头 0.5 秒车速到 490 厘米/秒、转角 0)。所以把每侧的扭矩拆成"共同部分"(管加速)和"差动部分"(管转向)分别算、分别限幅：
    #   差动 = 增益 * (转向量 - 当前两侧速度差的一半)，限在 上限 * 转向份额 以内；
    #   共同 = 增益 * (前进指令 - 当前平均速度)，限在 min(加速或刹车上限, 上限 - |差动|) 以内(转向先拿，剩下的给加速)；
    #          加速上限 AccelTorque 和刹车上限 BrakeTorque 都比总上限小得多：坦克起步、停车都要"肉"一点，
    #          而转向(尤其原地转)要用满总上限才转得动。共同部分和当前行驶方向相反 = 在减速，用刹车上限。
    #          在坡上往高处使劲时(车头朝上要往前的力，或车头朝下要往后的力)，上限再加 SlopeTorque * sin(坡角)，正好抵掉重力吃掉的那部分。
    #   左 = 共同 + 差动，右 = 共同 - 差动，再换算回目标速度(当前轮速 + 扭矩/增益)交给 DriveWheelsAtSpeed。
    # 转向份额：没有前进指令(原地转)时是 1，前进指令越大越小，到全速指令时是 TurnTorqueShare，免得一打方向就完全不加速。
    speed_left = g.value(parent, 'GetWheelSpeed', {'wheel': str(order.index('wheel_l_3'))})
    speed_right = g.value(parent, 'GetWheelSpeed', {'wheel': str(order.index('wheel_r_3'))})
    average = g.mul(g.add(speed_left, speed_right), '0.5')
    difference = g.mul(g.sub(speed_left, speed_right), '0.5')
    turn_limit = g.mul(torque_limit, g.value(M, 'MapRangeClamped', {
        'Value': g.value(M, 'Abs', {'A': g.get('ForwardCommand')}), 'InRangeA': '0.0', 'InRangeB': g.get('MaxSpeed'),
        'OutRangeA': '1.0', 'OutRangeB': g.get('TurnTorqueShare')}))
    turn_torque = g.value(M, 'FClamp', {
        'Value': g.mul(g.get('DriveGain'), g.sub(turn, difference)), 'Min': g.mul(turn_limit, '-1.0'), 'Max': turn_limit})
    common_wanted = g.mul(g.get('DriveGain'), g.sub(g.get('ForwardCommand'), average))
    braking = g.value(M, 'Less_DoubleDouble', {'A': g.mul(common_wanted, average), 'B': '0.0'})
    nose_up = (g.call(M, 'BreakVector', {'InVec': g.value(unreal.Actor, 'GetActorForwardVector')}), 'Z')   # = sin(车头仰角)
    uphill = g.value(M, 'FMax', {'A': g.mul(nose_up, g.value(M, 'SignOfFloat', {'A': common_wanted})), 'B': '0.0'})
    drive_limit = g.mul(g.add(g.value(M, 'SelectFloat', {'A': g.get('BrakeTorque'), 'B': g.get('AccelTorque'), 'bPickA': braking}),
                              g.mul(g.get('SlopeTorque'), uphill)),
                        g.div(torque_limit, g.get('MaxTorque')))   # 后坐期间一样打折
    common_limit = g.value(M, 'FMin', {'A': drive_limit, 'B': g.sub(torque_limit, g.value(M, 'Abs', {'A': turn_torque}))})
    common_torque = g.value(M, 'FClamp', {'Value': common_wanted, 'Min': g.mul(common_limit, '-1.0'), 'Max': common_limit})
    # 水上推进：浮在水上时履带够不着地，接着驱动轮子只是让履带空转(动画照样有)；车体靠这里直接加的力动。
    #   前进：目标速度 = 前进指令 / 最高速度 * WaterSpeed；加速度 = 增益 * (目标 - 当前沿车头的速度)，限幅，沿车头的水平方向推。
    #   转向：目标偏航角速度 = 转向指令 / 转向量 * WaterTurnRate；角加速度同样按差值比例并限幅。正的转向指令是右转 = 偏航角增大。
    in_water = g.branch(g.value(M, 'Greater_DoubleDouble', {'A': g.value(parent, 'GetWaterImmersion'), 'B': g.get('WaterDriveImmersion')}))
    water_target = g.mul(g.div(g.get('ForwardCommand'), g.get('MaxSpeed')), g.get('WaterSpeed'))
    water_accel = g.value(M, 'FClamp', {
        'Value': g.mul(g.get('WaterThrustGain'), g.sub(water_target, g.value(parent, 'GetForwardSpeed'))),
        'Min': g.mul(g.get('WaterMaxAccel'), '-1.0'), 'Max': g.get('WaterMaxAccel')})
    heading = g.call(M, 'BreakVector', {'InVec': g.value(unreal.Actor, 'GetActorForwardVector')})
    flat_forward = g.value(M, 'Normal', {'A': g.value(M, 'MakeVector', {'X': (heading, 'X'), 'Y': (heading, 'Y'), 'Z': '0.0'})})
    thrust = g.call(unreal.PrimitiveComponent, 'AddForce', {
        'self': g.get('carMesh'),
        'Force': g.value(M, 'Multiply_VectorFloat', {'A': flat_forward, 'B': g.mul(water_accel, g.value(unreal.PrimitiveComponent, 'GetMass', {'self': g.get('carMesh')}))}),
        'bAccelChange': 'false'})
    yaw_rate = (g.call(M, 'BreakVector', {'InVec': g.value(unreal.PrimitiveComponent, 'GetPhysicsAngularVelocityInDegrees', {'self': g.get('carMesh')})}), 'Z')
    yaw_target = g.mul(g.div(g.get('TurnCommand'), g.get('TurnSpeed')), g.get('WaterTurnRate'))
    yaw_accel = g.value(M, 'FClamp', {
        'Value': g.mul(g.get('WaterTurnGain'), g.sub(yaw_target, yaw_rate)),
        'Min': g.mul(g.get('WaterMaxTurnAccel'), '-1.0'), 'Max': g.get('WaterMaxTurnAccel')})
    steer = g.call(unreal.PrimitiveComponent, 'AddTorqueInDegrees', {
        'self': g.get('carMesh'), 'Torque': g.value(M, 'MakeVector', {'X': '0.0', 'Y': '0.0', 'Z': yaw_accel}), 'bAccelChange': 'true'})
    g.chain((driven, 'then'),
            drive_side('LeftWheels', speed_left, g.add(common_torque, turn_torque)),
            drive_side('RightWheels', speed_right, g.sub(common_torque, turn_torque)),
            in_water)
    g.chain((in_water, 'then'), thrust, steer)
    g.chain((driven, 'else'), g.set('ForwardCommand', '0.0'), g.set('TurnCommand', '0.0'), g.set('bAiming', 'false'), g.set('bFreeLook', 'false'))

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
    turret_target = g.value(M, 'SelectRotator', {
        'A': g.get('TurretRotation'), 'B': g.value(M, 'MakeRotator', {'Roll': '0.0', 'Pitch': '0.0', 'Yaw': (look, 'Yaw')}), 'bPickA': g.get('bFreeLook')})
    set_turret = g.set('TurretRotation', g.value(M, 'RInterpTo_Constant', {
        'Current': g.get('TurretRotation'), 'Target': turret_target, 'DeltaTime': dt, 'InterpSpeed': g.get('TurretSpeed')}))
    apply_turret = g.call(parent, 'SetBoneTransform', {'bone': 'turret', 'rotation': g.get('TurretRotation'), 'scale': one})
    gun_target = g.value(M, 'SelectFloat', {'A': g.get('GunPitch'), 'B': g.value(M, 'FClamp', {
        'Value': g.add((look, 'Pitch'), g.mul(g.get('GunPitchOffset'), g.sub('1.0', g.get('AimAlpha')))),
        'Min': g.get('GunPitchMin'), 'Max': g.get('GunPitchMax')}), 'bPickA': g.get('bFreeLook')})
    set_gun = g.set('GunPitch', g.value(M, 'FInterpTo_Constant', {
        'Current': g.get('GunPitch'), 'Target': gun_target, 'DeltaTime': dt, 'InterpSpeed': g.get('GunSpeed')}))
    apply_gun = g.call(parent, 'SetBoneTransform', {
        'bone': 'gun', 'rotation': g.value(M, 'MakeRotator', {'Roll': '0.0', 'Pitch': g.get('GunPitch'), 'Yaw': '0.0'}), 'scale': one})
    g.chain((steps, 'then_2'), set_turret, apply_turret, set_gun, apply_gun)

    # 3) 开炮冷却倒计时
    g.chain((steps, 'then_3'), g.set('FireCooldown', g.sub(g.get('FireCooldown'), dt)), g.set('RecoilTimer', g.sub(g.get('RecoilTimer'), dt)))

    # 4) 排气烟：有行驶指令时发射。只在"该不该发射"变了的那一帧开关一次(每帧都调激活的话，粒子系统有可能每帧被重置)。
    changed = g.branch(g.value(M, 'NotEqual_BoolBool', {'A': moving, 'B': g.get('bExhaustOn')}))
    g.chain((steps, 'then_4'), changed)
    g.chain((changed, 'then'), g.set('bExhaustOn', moving), exhaust('ExhaustLeft', g.get('bExhaustOn')), exhaust('ExhaustRight', g.get('bExhaustOn')))

    # 5) 瞄准镜头：AimAlpha 在 0(平时，第三人称跟在车后)和 1(瞄准，相机收到炮塔顶上)之间平滑变化，
    #    相机臂长和臂根位置按它插值。坦克车体挡不住瞄准点了；瞄准时炮管俯仰直接跟镜头(上面的偏移量乘了 1-AimAlpha)。
    set_alpha = g.set('AimAlpha', g.value(M, 'FInterpTo', {
        'Current': g.get('AimAlpha'), 'Target': g.value(M, 'SelectFloat', {'A': '1.0', 'B': '0.0', 'bPickA': g.get('bAiming')}),
        'DeltaTime': dt, 'InterpSpeed': g.get('AimSpeed')}))
    set_arm = g.prop_set(unreal.SpringArmComponent, 'TargetArmLength', g.get('cameraBoom'),
                         g.value(M, 'Lerp', {'A': g.get('CameraArm'), 'B': '0.0', 'Alpha': g.get('AimAlpha')}))
    set_boom = g.call(unreal.SceneComponent, 'K2_SetRelativeLocation', {
        'self': g.get('cameraBoom'), 'NewLocation': g.value(M, 'VLerp', {'A': g.get('CameraPosition'), 'B': g.get('AimPosition'), 'Alpha': g.get('AimAlpha')}),
        'bSweep': 'false', 'bTeleport': 'false'})
    g.chain((steps, 'then_5'), set_alpha, set_arm, set_boom)

    # ---- 车灯：灯罩亮度 = Brightness；前大灯在亮着且不是运动学(远处)时显示 ----
    lights = g.event('SetLightBrightness')
    set_lamps = g.call(unreal.PrimitiveComponent, 'SetCustomPrimitiveDataFloat', {'self': g.get('Lamps'), 'DataIndex': '0', 'Value': (lights, 'brightness')})
    show = g.value(M, 'BooleanAND', {
        'A': g.value(M, 'Greater_DoubleDouble', {'A': (lights, 'brightness'), 'B': '0.0'}),
        'B': g.value(M, 'Not_PreBool', {'A': (lights, 'bKinematic')})})
    g.chain(lights, set_lamps, *[g.call(unreal.SceneComponent, 'SetVisibility', {'self': g.get(name), 'bNewVisibility': show}) for name, _ in HEADLIGHTS])

    return g.finish(), left, right


def main():
    need(unreal.ForeverAssetTools.mount_content('/Sample/', CONTENT), 'mount ' + CONTENT)
    need(os.path.exists(RIG), 'rig.json (run make_tank_glb.py first): ' + RIG)
    with open(RIG, encoding='utf-8') as handle:
        rig = json.load(handle)

    import_sounds()
    exhaust_system, flash_system, smoke_system = make_effects()
    make_explosion(flash_system, smoke_system)
    wheel_class = make_wheel()
    shell_dump = make_shell()
    widgets, hud_dump = make_widgets()
    tank_dump, left, right = make_tank(rig, wheel_class, exhaust_system, widgets)

    for title, dump in (('BP_TankShell', shell_dump), ('BP_TankElement', tank_dump), ('WBP_TankHud', hud_dump)):
        log('---- %s: %d nodes' % (title, sum(1 for line in dump.splitlines() if line.startswith('['))))
        for line in dump.splitlines():
            log('  ' + line)

    # ---- 回读核对：重新加载生成的类，确认关键设置真的存进去了 ----
    tank = unreal.get_default_object(need(unreal.load_class(None, ROOT + '/Actor/BP_TankElement.BP_TankElement_C'), 'tank class'))
    need(list(tank.get_editor_property('LeftWheels')) == left and list(tank.get_editor_property('RightWheels')) == right, 'wheel groups')
    need(abs(tank.get_editor_property('MaxSpeed') - MAX_SPEED) < 1e-3, 'MaxSpeed default')
    for expected in ('ControlMove', 'ControlDrive', 'ControlBrake', 'ControlPrimary', 'ControlSecondary', 'SendVehicleAction', 'DriveWheelsAtSpeed',
                     'in  bAddToCurrent = true', 'in  TargetArmLength <-',
                     'SetBoneChainPhase', 'in  bone = turret', 'in  bone = gun', 'in  prefix = track_l_', 'in  socket = muzzle'):
        need(expected in tank_dump, 'tank graph has %r' % expected)
    need(tank.get_editor_property('hud_widget_class') == widgets['hud'], 'hud_widget_class default')
    need(abs(tank.get_editor_property('water_buoyancy_ratio') - WATER_BUOYANCY) < 1e-3, 'water_buoyancy_ratio default')
    for expected in ('SetLightBrightness', 'in  DataIndex = 0', 'Get HeadLightL', 'Get HeadLightR', 'bNewVisibility', 'ControlFreeLook', 'bFreeLook', 'ShowWidget', 'HideWidget', 'WBP_TankCrosshair', 'AccelTorque', 'BrakeTorque', 'SlopeTorque', 'GetWaterImmersion', 'WaterThrustGain', 'in  bAccelChange = true'):
        need(expected in tank_dump, 'tank graph has %r' % expected)
    for expected in ('GetOwnerActor', 'in  B = 0.036', 'Get SpeedText', 'in  InText <-'):   # 引擎自带函数的节点标题是本地化的，只比对引脚
        need(expected in hud_dump, 'hud graph has %r' % expected)
    for expected in ('ApplyChange', 'SetLocalVector', 'in  bShouldIgnore = true', 'in  name = position'):
        need(expected in shell_dump, 'shell graph has %r' % expected)
    log('wheels left %s right %s' % (left, right))
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
