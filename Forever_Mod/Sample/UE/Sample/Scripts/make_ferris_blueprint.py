# 生成摩天轮(building_ferris，Sample mod)的 Actor 蓝图 /Sample/Ferris/Actor/BP_FerrisWheel。可重复跑：已有的蓝图原地更新，事件图清空重建。
#   父类是主程序的 SceneElement：显示距离(loadDistance)填在蓝图的类默认值里，不跟所在建筑的近处加载走。
#   组件：Base(支架和站台，根组件，不动) -> Axle(转轴，只有它在转) -> Wheel(转轮网格) 和 Gondola_00..17(18 个轿厢，在吊点上)
#         Spin(引擎的 RotatingMovementComponent，开始时把它要转的组件设成 Axle)
#   转轴为什么单独一个组件、还横过来放：转轮的轴是模型的 Y 轴，直接转 Wheel 就是改它的"俯仰"。引擎把朝向存成 偏航/俯仰/翻滚 三个角，
#   俯仰到正负 90 度附近(差 0.08 度以内)会被取整成正好 90 度；转轮每帧只转 0.02 度，转到四分之一圈就一直被取整回去，停在那里不动了
#   (2026-12-22 用户发现转轮不转，就是这个)。所以加一个 Axle，先绕竖轴转 90 度让它自己的 X 轴对着转轮的轴，转动改成绕 X 的"翻滚"，
#   俯仰始终是 0，没有这个问题。Wheel 网格再转回 -90 度，样子不变。
#   轿厢跟着转轮走位置，但朝向不跟(组件的"绝对旋转")：开始时把每个轿厢的朝向设成和整座摩天轮一样，之后地板一直水平、门一直朝站台那一侧。
#   蓝图里没有每帧执行的节点：转动是引擎组件自己做的。
# 模型由主工程的 Tools/Internal/Props/fam_ferris.py 生成、import_props.py(PROPS_PROJECT=sample)导入到 /Sample/Model/Mesh，要先导入。
# 设计、尺寸、已知限制见 Forever_Mod/Sample/Cpp/Sample/building_ferris.md。
#
# 在**主工程**的编辑器里跑(要用主工程的类和 ForeverTools 模块)。脚本自己把 Sample 插件的内容目录挂成 /Sample。主工程和迷你工程的编辑器都要关着：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 之后跑迷你工程的 pak.bat，打包版的游戏才用得上。日志前缀 FERRISBP，最后一行 "done ok" 才算成功。
# 改了组件的挂接关系(谁挂在谁下面)时，先把 Plugins/Sample/Content/Ferris/Actor/BP_FerrisWheel.uasset 删掉再跑：同名组件是原地复用的，不会改挂到新的父组件上。
import math
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Sample', 'Content')).replace(os.sep, '/')
BLUEPRINT = '/Sample/Ferris/Actor/BP_FerrisWheel'
MESH = '/Sample/Model/Mesh/'
tools = unreal.ForeverBlueprintTools

# ---- 可调参数(和 fam_ferris.py 的模型尺寸对应，改模型要一起改) ----
HUB_HEIGHT = 3350.0        # 轮心离地，厘米
HANG_RADIUS = 3000.0       # 吊点到轮心的距离
GONDOLAS = 18              # 轿厢数，吊点从转轮自己的 +X 方向起每 20 度一个
COLORS = ('Red', 'Yellow', 'Blue')
ROUND_SECONDS = 450.0      # 转一圈的秒数。轿厢线速度 = 2*pi*30米/450秒，约 0.42 米/秒，经过站台时人来得及走进去
LOAD_DISTANCE = 150000.0   # 相机离它 1500 米以内才有；销毁距离不填，主程序取 1.15 倍


def log(text):
    unreal.log_warning('FERRISBP ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


def mesh(name):
    return need(unreal.EditorAssetLibrary.load_asset(MESH + name), MESH + name + ' (run import_props.py with PROPS_PROJECT=sample first)')


def main():
    need(unreal.ForeverAssetTools.mount_content('/Sample/', CONTENT), 'mount ' + CONTENT)
    parent = need(unreal.load_class(None, '/Script/Forever.SceneElement'), 'SceneElement class')
    bp = need(tools.get_or_create_blueprint(BLUEPRINT, parent), 'BP_FerrisWheel')

    base = need(tools.add_component(bp, unreal.StaticMeshComponent, 'Base', 'None', 'None'), 'Base')
    base.set_editor_property('static_mesh', mesh('SM_Ferris_Base'))
    base.set_editor_property('mobility', unreal.ComponentMobility.STATIC)

    axle = need(tools.add_component(bp, unreal.SceneComponent, 'Axle', 'Base', 'None'), 'Axle')
    axle.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    axle.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, HUB_HEIGHT))
    axle.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=90.0))   # 自己的 X 轴 = 转轮的轴(整座的 Y)

    wheel = need(tools.add_component(bp, unreal.StaticMeshComponent, 'Wheel', 'Axle', 'None'), 'Wheel')
    wheel.set_editor_property('static_mesh', mesh('SM_Ferris_Wheel'))
    wheel.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    wheel.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, 0.0))
    wheel.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0))  # 抵消转轴的 90 度，网格的样子不变
    wheel.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)     # 转轮够不着，不设碰撞
    wheel.set_editor_property('can_character_step_up_on', unreal.CanBeCharacterBase.ECB_NO)

    names = []
    for i in range(GONDOLAS):
        angle = math.radians(i * 360.0 / GONDOLAS)
        name = 'Gondola_%02d' % i
        gondola = need(tools.add_component(bp, unreal.StaticMeshComponent, name, 'Axle', 'None'), name)
        gondola.set_editor_property('static_mesh', mesh('SM_Ferris_Gondola_' + COLORS[i % len(COLORS)]))
        gondola.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
        # 吊点在整座的坐标里是 (R cos, 0, R sin)；转轴横过来了(它的 Y 轴 = 整座的 -X)，换到转轴自己的坐标里是 (0, -R cos, R sin)
        gondola.set_editor_property('relative_location', unreal.Vector(0.0, -HANG_RADIUS * math.cos(angle), HANG_RADIUS * math.sin(angle)))
        gondola.set_editor_property('absolute_rotation', True)             # 位置跟转轮，朝向不跟：地板一直水平
        gondola.set_collision_profile_name('BlockAllDynamic')              # 会动的东西；人站在上面被带着走
        names.append(name)

    spin = need(tools.add_component(bp, unreal.RotatingMovementComponent, 'Spin', 'None', 'None'), 'Spin')
    spin.set_editor_property('rotation_rate', unreal.Rotator(roll=360.0 / ROUND_SECONDS, pitch=0.0, yaw=0.0))   # 绕转轴自己的 X 轴
    spin.set_editor_property('auto_register_updated_component', False)     # 不让它默认去转根组件(那样整座都转)，开始时指定 Axle

    defaults = unreal.get_default_object(bp.generated_class())
    defaults.set_editor_property('load_distance', LOAD_DISTANCE)

    # ---- 事件图：只有开始时的一串 ----
    tools.clear_event_graph(bp)

    def get(name):
        return need(tools.add_variable_get(bp, name), 'get ' + name), name

    def call(owner, function, pins):
        node = need(tools.add_call(bp, owner, function), 'call ' + function)
        for pin, value in pins.items():
            if isinstance(value, tuple):
                need(tools.connect(bp, value[0], value[1], node, pin), 'connect -> ' + pin)
            else:
                need(tools.set_pin_default(bp, node, pin, str(value)), 'default ' + pin)
        return node

    previous = need(tools.add_event(bp, 'ReceiveBeginPlay'), 'BeginPlay')
    steps = [call(unreal.MovementComponent, 'SetUpdatedComponent', {'self': get('Spin'), 'NewUpdatedComponent': get('Axle')})]
    rotation = (call(unreal.Actor, 'K2_GetActorRotation', {}), 'ReturnValue')
    for name in names:
        steps.append(call(unreal.SceneComponent, 'K2_SetWorldRotation', {'self': get(name), 'NewRotation': rotation, 'bSweep': 'false', 'bTeleport': 'true'}))
    for step in steps:
        need(tools.connect(bp, previous, 'then', step, 'execute'), 'exec link')
        previous = step

    errors = tools.compile_and_save(bp)
    if errors:
        log('compile messages: ' + errors)
    need('Error' not in errors, 'compile')
    dump = tools.dump_event_graph(bp)
    for line in dump.splitlines():
        log('  ' + line)

    # ---- 回读核对 ----
    loaded = need(unreal.load_class(None, BLUEPRINT + '.BP_FerrisWheel_C'), 'reload class')
    cdo = unreal.get_default_object(loaded)
    need(abs(cdo.get_editor_property('load_distance') - LOAD_DISTANCE) < 1.0, 'load_distance default')
    # 引擎自带函数的节点标题是本地化的，只比对引脚
    need(dump.count('in  bTeleport = true') == GONDOLAS and 'NewUpdatedComponent' in dump, 'graph nodes')
    log('gondolas %d, round %.0f s, load distance %.0f cm' % (GONDOLAS, ROUND_SECONDS, LOAD_DISTANCE))
    log('done ok')


try:
    main()
except Exception:
    log('FAILED ' + traceback.format_exc())
