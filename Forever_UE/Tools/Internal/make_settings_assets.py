# 生成设置界面相关的资产(关掉编辑器后用 UE 命令行跑；可以重复跑，已有的资产重新生成)：
#   1. 声音分类和混音(/Game/Asset/Core/Sound/Class)：SC_World(项目默认声音分类，DefaultEngine.ini)、SC_Track(音乐音轨组件用的中性分类)、
#      SM_Volume(调"世界声音"音量的混音，UForeverMusicFrameworkComponent运行时设覆盖)。
#   2. IMC_Default 去掉键盘的移动映射(WASD、方向键)：移动键改成设置里可改的四个单键动作，由UForeverKeyBindingSubsystem在运行时映射到IA_Move。
#      手柄的移动/视角映射不动。
#   3. 设置界面的三个 WBP(/Game/Blueprint/UI/Settings)：WBP_Settings、WBP_KeyBindingRow、WBP_VolumeRow，父类是C++的USettingsWidget/
#      UKeyBindingRowWidget/UVolumeRowWidget，控件名和C++的绑定一致(见Source/Forever/UI/Settings/SettingsWidget.md)。UE默认样式，
#      生成后可以在编辑器里手工调——注意重新跑本脚本会覆盖手工改动，只想重做某一样时用SETTINGS_PART。
# 运行：
#   UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 可选环境变量 SETTINGS_PART=sound,input,ui 只做其中几步(默认全做)。日志前缀 SETTINGS，最后一行 "done ok" 才算成功。
import os
import traceback

import unreal

SOUND_DIR = '/Game/Asset/Core/Sound/Class'
UI_DIR = '/Game/Blueprint/UI/Settings'
IMC_DEFAULT = '/Game/Blueprint/Player/Input/IMC_Default'
IA_MOVE = '/Game/Blueprint/Player/Input/Actions/IA_Move'

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
wtools = unreal.ForeverWidgetTools
PARTS = [p.strip() for p in os.environ.get('SETTINGS_PART', 'sound,input,ui').split(',') if p.strip()]


def log(text):
    unreal.log_warning('SETTINGS ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


# ---------------------------------------------------------------- 1. 声音分类和混音
def make_sound():
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, cls, factory in (('SC_World', unreal.SoundClass, unreal.SoundClassFactory()),
                               ('SC_Track', unreal.SoundClass, unreal.SoundClassFactory()),
                               ('SM_Volume', unreal.SoundMix, unreal.SoundMixFactory())):
        path = SOUND_DIR + '/' + name
        if eal.does_asset_exist(path):
            log('exists ' + path)
            continue
        need(asset_tools.create_asset(name, SOUND_DIR, cls, factory), 'create ' + path)
        eal.save_asset(path, only_if_is_dirty=False)
        log('created ' + path)


# ---------------------------------------------------------------- 2. IMC_Default 去掉键盘移动
def make_input():
    imc = need(eal.load_asset(IMC_DEFAULT), IMC_DEFAULT)
    move = need(eal.load_asset(IA_MOVE), IA_MOVE)
    removed = 0
    for key in ('W', 'S', 'A', 'D', 'Up', 'Down', 'Left', 'Right'):
        before = len(imc.get_editor_property('default_key_mappings').get_editor_property('mappings'))
        k = unreal.Key()
        k.set_editor_property('key_name', key)
        imc.unmap_key(move, k)
        removed += before - len(imc.get_editor_property('default_key_mappings').get_editor_property('mappings'))
    eal.save_loaded_asset(imc, False)
    left = [str(m.get_editor_property('key').get_editor_property('key_name')) for m in imc.get_editor_property('default_key_mappings').get_editor_property('mappings')]
    log('IMC_Default removed %d keyboard move mappings, left %s' % (removed, left))


# ---------------------------------------------------------------- 3. 设置界面 WBP
def widget_blueprint(name, parent_class_path, root_class):
    parent = need(unreal.load_class(None, parent_class_path), parent_class_path + ' (build the UE module first)')
    bp = need(wtools.get_or_create_widget_blueprint(UI_DIR + '/' + name, parent), name)
    wtools.clear_widgets(bp)
    root = need(wtools.add_widget(bp, root_class, 'Root', 'None'), name + ' root')
    return bp, root


def add(bp, cls, name, parent):
    return need(wtools.add_widget(bp, cls, name, parent), name)


def text(bp, name, parent, value, size=16):
    block = add(bp, unreal.TextBlock, name, parent)
    block.set_editor_property('text', value)
    font = block.get_editor_property('font')
    font.set_editor_property('size', size)
    block.set_editor_property('font', font)
    return block


def button(bp, name, parent, label, size=16):
    b = add(bp, unreal.Button, name, parent)
    text(bp, name + 'Label', name, label, size)
    return b


def box_slot(widget, fill=False, padding=(4.0, 4.0, 4.0, 4.0), valign=None, halign=None):
    """竖排/横排框里的控件布局：fill=占满剩余空间，否则按内容大小。"""
    slot = need(widget.get_editor_property('slot'), 'slot of ' + widget.get_name())
    rule = unreal.SlateSizeRule.FILL if fill else unreal.SlateSizeRule.AUTOMATIC
    slot.set_size(unreal.SlateChildSize(1.0, rule))
    slot.set_padding(unreal.Margin(*padding))
    if valign is not None:
        slot.set_vertical_alignment(valign)
    if halign is not None:
        slot.set_horizontal_alignment(halign)


def size_box(bp, name, parent, width):
    box = add(bp, unreal.SizeBox, name, parent)
    box.set_editor_property('width_override', width)
    box.set_editor_property('override_width_override', True)
    return box


def compile_save(bp):
    errors = tools.compile_and_save(bp)
    if errors:
        log('compile messages for %s:\n%s' % (bp.get_name(), errors))
    need('Error' not in errors, 'compile ' + bp.get_name())


def make_key_row():
    # 一行：[动作名 200px] [按键选择 220px] [默认] [提示(占满)]
    bp, root = widget_blueprint('WBP_KeyBindingRow', '/Script/Forever.KeyBindingRowWidget', unreal.HorizontalBox)
    name_box = size_box(bp, 'NameBox', 'Root', 200.0)
    box_slot(name_box, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    text(bp, 'NameText', 'NameBox', '动作')
    key_box = size_box(bp, 'KeyBox', 'Root', 220.0)
    box_slot(key_box, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    add(bp, unreal.InputKeySelector, 'KeySelector', 'KeyBox')
    reset = button(bp, 'ResetButton', 'Root', '默认')
    box_slot(reset, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    hint = text(bp, 'HintText', 'Root', '', 14)
    hint.set_editor_property('color_and_opacity', unreal.SlateColor(unreal.LinearColor(1.0, 0.8, 0.3, 1.0)))
    box_slot(hint, fill=True, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    compile_save(bp)
    return bp


def make_volume_row():
    # 一行：[类别名 200px] [滑条(占满)] [百分比 70px]
    bp, root = widget_blueprint('WBP_VolumeRow', '/Script/Forever.VolumeRowWidget', unreal.HorizontalBox)
    name_box = size_box(bp, 'NameBox', 'Root', 200.0)
    box_slot(name_box, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    text(bp, 'NameText', 'NameBox', '声音')
    slider = add(bp, unreal.Slider, 'VolumeSlider', 'Root')
    box_slot(slider, fill=True, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    value_box = size_box(bp, 'ValueBox', 'Root', 70.0)
    box_slot(value_box, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    text(bp, 'ValueText', 'ValueBox', '100%')
    compile_save(bp)
    return bp


def make_settings(key_row, volume_row):
    bp, root = widget_blueprint('WBP_Settings', '/Script/Forever.SettingsWidget', unreal.CanvasPanel)
    # 居中一块面板(半透明深色底)，里面竖排：标签栏、页面切换器。
    panel = add(bp, unreal.Border, 'Panel', 'Root')
    panel.set_editor_property('brush_color', unreal.LinearColor(0.02, 0.02, 0.03, 0.92))
    panel.set_editor_property('padding', unreal.Margin(16.0, 16.0, 16.0, 16.0))
    slot = panel.get_editor_property('slot')
    slot.set_anchors(unreal.Anchors(unreal.Vector2D(0.5, 0.5), unreal.Vector2D(0.5, 0.5)))
    slot.set_alignment(unreal.Vector2D(0.5, 0.5))
    slot.set_position(unreal.Vector2D(0.0, 0.0))
    slot.set_auto_size(False)
    slot.set_size(unreal.Vector2D(1100.0, 760.0))
    add(bp, unreal.VerticalBox, 'Main', 'Panel')

    # 标签栏：四个标签 + 右边的关闭
    tabs = add(bp, unreal.HorizontalBox, 'TabBar', 'Main')
    box_slot(tabs)
    for name, label in (('GraphicsTabButton', '画面'), ('ControlsTabButton', '操控'), ('FilesTabButton', '文件'), ('AudioTabButton', '声音')):
        box_slot(button(bp, name, 'TabBar', label, 18))
    spacer = add(bp, unreal.Spacer, 'TabSpacer', 'TabBar')
    box_slot(spacer, fill=True)
    box_slot(button(bp, 'CloseButton', 'TabBar', '关闭', 18))

    # 页面切换器：子页顺序 0画面 1操控 2文件 3声音(C++按这个顺序切)
    switcher = add(bp, unreal.WidgetSwitcher, 'TabSwitcher', 'Main')
    box_slot(switcher, fill=True, padding=(4.0, 12.0, 4.0, 4.0))

    # 0 画面：画质档位 [名字 200px] [下拉框 220px]，选项C++填
    add(bp, unreal.VerticalBox, 'GraphicsPage', 'TabSwitcher')
    quality = add(bp, unreal.HorizontalBox, 'GraphicsQualityRow', 'GraphicsPage')
    box_slot(quality)
    quality_label = size_box(bp, 'GraphicsQualityLabelBox', 'GraphicsQualityRow', 200.0)
    box_slot(quality_label, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    text(bp, 'GraphicsQualityLabel', 'GraphicsQualityLabelBox', '画质')
    quality_box = size_box(bp, 'GraphicsQualityComboBox', 'GraphicsQualityRow', 220.0)
    box_slot(quality_box, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    add(bp, unreal.ComboBoxString, 'GraphicsQualityCombo', 'GraphicsQualityComboBox')

    # 1 操控：鼠标灵敏度、Y轴反转、键位列表(滚动)、全部恢复默认
    add(bp, unreal.VerticalBox, 'ControlsPage', 'TabSwitcher')
    mouse = add(bp, unreal.HorizontalBox, 'MouseRow', 'ControlsPage')
    box_slot(mouse)
    mouse_box = size_box(bp, 'MouseLabelBox', 'MouseRow', 200.0)
    box_slot(mouse_box, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    text(bp, 'MouseSensitivityLabel', 'MouseLabelBox', '鼠标灵敏度')
    sensitivity = add(bp, unreal.Slider, 'MouseSensitivitySlider', 'MouseRow')
    box_slot(sensitivity, fill=True, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    value_box = size_box(bp, 'MouseValueBox', 'MouseRow', 70.0)
    box_slot(value_box, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    text(bp, 'MouseSensitivityText', 'MouseValueBox', '1.00')
    invert = add(bp, unreal.HorizontalBox, 'InvertRow', 'ControlsPage')
    box_slot(invert)
    box_slot(add(bp, unreal.CheckBox, 'InvertMouseYCheck', 'InvertRow'), valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    box_slot(text(bp, 'InvertMouseYLabel', 'InvertRow', '鼠标 Y 轴反转'), valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
    keys = add(bp, unreal.ScrollBox, 'KeyBindingList', 'ControlsPage')
    box_slot(keys, fill=True, padding=(4.0, 8.0, 4.0, 8.0))
    box_slot(button(bp, 'ResetAllKeysButton', 'ControlsPage', '全部按键恢复默认'), halign=unreal.HorizontalAlignment.H_ALIGN_LEFT)

    # 2 文件：截屏路径、默认存档路径，各一行 [路径(占满)] [选择] [恢复默认]
    add(bp, unreal.VerticalBox, 'FilesPage', 'TabSwitcher')
    for prefix, label in (('Screenshot', '截屏路径'), ('Save', '默认存档路径(只是保存对话框一打开所在的文件夹)')):
        box_slot(text(bp, prefix + 'Label', 'FilesPage', label))
        row = add(bp, unreal.HorizontalBox, prefix + 'Row', 'FilesPage')
        box_slot(row, padding=(4.0, 0.0, 4.0, 16.0))
        path = text(bp, prefix + 'PathText', prefix + 'Row', '', 14)
        path.set_editor_property('auto_wrap_text', True)
        box_slot(path, fill=True, valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
        box_slot(button(bp, 'Pick' + prefix + 'Button', prefix + 'Row', '选择'), valign=unreal.VerticalAlignment.V_ALIGN_CENTER)
        box_slot(button(bp, 'Reset' + prefix + 'Button', prefix + 'Row', '恢复默认'), valign=unreal.VerticalAlignment.V_ALIGN_CENTER)

    # 3 声音：每个声音类别一行(运行时按类别表生成)
    add(bp, unreal.VerticalBox, 'AudioPage', 'TabSwitcher')
    box_slot(add(bp, unreal.VerticalBox, 'VolumeList', 'AudioPage'))

    # 行的界面类
    default = unreal.get_default_object(need(bp.generated_class(), 'WBP_Settings class'))
    default.set_editor_property('key_binding_row_class', need(key_row.generated_class(), 'key row class'))
    default.set_editor_property('volume_row_class', need(volume_row.generated_class(), 'volume row class'))
    compile_save(bp)


def make_ui():
    eal.make_directory(UI_DIR)
    key_row = make_key_row()
    volume_row = make_volume_row()
    make_settings(key_row, volume_row)
    log('ui built in ' + UI_DIR)


def main():
    if 'sound' in PARTS:
        make_sound()
    if 'input' in PARTS:
        make_input()
    if 'ui' in PARTS:
        make_ui()
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
