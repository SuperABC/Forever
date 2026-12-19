# 蓝图节点图工具(unreal.ForeverBlueprintTools，主工程Source/ForeverTools)的自检(2026-12-10)：生成一个父类是主程序
# AVehicleElement的蓝图/Sample/ToolCheck/BP_ToolCheck(存在Sample插件目录里)，加一个组件、几个变量、一小段事件图，编译，核对导出的图。
# 用来确认工具的每种节点都能用，改了ForeverTools之后跑它。在**主工程**的编辑器里跑(脚本自己把Sample插件的内容目录挂成/Sample)：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 默认检查完把这个蓝图删掉；环境变量TOOLCHECK_KEEP=1时留着(验证pak.bat能把载具子类蓝图cook进pak时用，验完手动删目录)。
# 日志前缀TOOLCHECK，最后一行"done ok"才算成功。
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Sample', 'Content')).replace('\\', '/')
PATH = '/Sample/ToolCheck/BP_ToolCheck'
tools = unreal.ForeverBlueprintTools


def log(text):
    unreal.log_warning('TOOLCHECK ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('check failed: ' + what)


def main():
    need(unreal.ForeverAssetTools.mount_content('/Sample/', CONTENT), 'mount ' + CONTENT)
    parent = unreal.load_class(None, '/Script/Forever.VehicleElement')
    need(parent is not None, 'main-program class /Script/Forever.VehicleElement is available in this editor')
    change_library = unreal.load_class(None, '/Script/Forever.ForeverChangeLibrary')
    need(change_library is not None, '/Script/Forever.ForeverChangeLibrary is available')

    bp = tools.get_or_create_blueprint(PATH, parent)
    need(bp is not None, 'blueprint created')

    # 组件：挂在父类C++的CarMesh下面；变量：一个数字、一个整数数组。
    arrow = tools.add_component(bp, unreal.ArrowComponent, 'CheckArrow', 'CarMesh', 'none_socket')
    need(arrow is not None, 'component added under the inherited CarMesh')
    need(tools.get_inherited_component(bp, 'VehicleMovement') is not None, 'inherited VehicleMovement template found')
    need(tools.add_variable(bp, 'MaxSpeed', 'float', '800.0'), 'float variable')
    need(tools.add_variable(bp, 'LeftWheels', 'int[]', '(0,2)'), 'int array variable')
    need(tools.add_variable(bp, 'bFired', 'bool', 'false'), 'bool variable')

    tools.clear_event_graph(bp)
    # ControlPrimary(bPressed) -> Branch -> [真] SendVehicleAction("fire","muzzle") -> Set bFired=true
    event = tools.add_event(bp, 'ControlPrimary')
    branch = tools.add_branch(bp)
    send = tools.add_call(bp, parent, 'SendVehicleAction')
    set_fired = tools.add_variable_set(bp, 'bFired')
    need(event and branch and send and set_fired, 'event / branch / call / variable-set nodes created')
    log('ControlPrimary pins: %s' % list(tools.get_pins(bp, event)))
    log('SendVehicleAction pins: %s' % list(tools.get_pins(bp, send)))
    need(tools.connect(bp, event, 'then', branch, 'execute'), 'event -> branch')
    need(tools.connect(bp, event, 'bPressed', branch, 'Condition'), 'bPressed -> Condition')
    need(tools.connect(bp, branch, 'then', send, 'execute'), 'branch true -> call')
    need(tools.set_pin_default(bp, send, 'action', 'fire'), 'pin default action')
    need(tools.set_pin_default(bp, send, 'socket', 'muzzle'), 'pin default socket')
    need(tools.connect(bp, send, 'then', set_fired, 'execute'), 'call -> set')
    need(tools.set_pin_default(bp, set_fired, 'bFired', 'true'), 'set value')

    # ControlDrive(throttle, brake, steer) -> DriveWheelsAtSpeed(LeftWheels, throttle * MaxSpeed, 2.0, 5000) ；顺带用上顺序节点和静态库函数。
    drive = tools.add_event(bp, 'ControlDrive')
    sequence = tools.add_sequence(bp, 3)
    multiply = tools.add_call(bp, unreal.MathLibrary, 'Multiply_DoubleDouble')
    get_speed = tools.add_variable_get(bp, 'MaxSpeed')
    get_wheels = tools.add_variable_get(bp, 'LeftWheels')
    wheels = tools.add_call(bp, parent, 'DriveWheelsAtSpeed')
    apply_change = tools.add_call(bp, change_library, 'ApplyChange')
    need(drive and sequence and multiply and get_speed and get_wheels and wheels and apply_change, 'second chain nodes created')
    need(tools.connect(bp, drive, 'then', sequence, 'execute'), 'drive -> sequence')
    need(tools.connect(bp, drive, 'throttle', multiply, 'A'), 'throttle -> multiply')
    need(tools.connect(bp, get_speed, 'MaxSpeed', multiply, 'B'), 'MaxSpeed -> multiply')
    need(tools.connect(bp, sequence, 'then_0', wheels, 'execute'), 'sequence 0 -> DriveWheelsAtSpeed')
    need(tools.connect(bp, get_wheels, 'LeftWheels', wheels, 'wheels'), 'LeftWheels -> wheels')
    need(tools.connect(bp, multiply, 'ReturnValue', wheels, 'targetSpeed'), 'product -> targetSpeed')
    need(tools.set_pin_default(bp, wheels, 'gain', '2.0'), 'gain')
    need(tools.set_pin_default(bp, wheels, 'maxTorque', '5000.0'), 'maxTorque')
    need(tools.connect(bp, sequence, 'then_2', apply_change, 'execute'), 'sequence 2 -> ApplyChange')
    need(tools.set_pin_default(bp, apply_change, 'change', '{ "type": "debug_print", "content": "\\"tool check\\"" }'), 'change text')
    # 连不上的要老实返回False：执行引脚接到数据引脚、不存在的引脚名。(布尔接数字不算：引擎会自动插转换节点，是合法连接。)
    need(not tools.connect(bp, event, 'then', wheels, 'gain'), 'an exec -> data connection is refused')
    need(not tools.connect(bp, event, 'no_such_pin', wheels, 'gain'), 'a missing pin is refused')

    errors = tools.compile_and_save(bp)
    log('compile result: %r' % errors)
    need('Error' not in errors, 'blueprint compiles without errors')
    dump = tools.dump_event_graph(bp)
    for line in dump.splitlines():
        log('  ' + line)
    # 节点标题随编辑器语言变(中文环境下事件/分支是中文)，只核对不随语言变的：函数名、默认值、连线。
    for expected in ('SendVehicleAction', 'DriveWheelsAtSpeed', 'ApplyChange', 'in  action = fire', 'in  socket = muzzle',
                     'in  wheels <- [8].LeftWheels', 'out bPressed -> [1].Condition'):
        need(expected.lower() in dump.lower(), 'dump mentions %r' % expected)

    generated = unreal.load_class(None, PATH + '.BP_ToolCheck_C')
    need(generated is not None, 'generated class loads')
    cdo = unreal.get_default_object(generated)
    need(abs(cdo.get_editor_property('MaxSpeed') - 800.0) < 1e-6, 'variable default 800 on the class default object')
    need(list(cdo.get_editor_property('LeftWheels')) == [0, 2], 'array default (0,2)')

    if os.environ.get('TOOLCHECK_KEEP', '') != '1':
        unreal.EditorAssetLibrary.delete_directory('/Sample/ToolCheck')
        log('removed /Sample/ToolCheck')
    else:
        log('kept ' + PATH)
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
