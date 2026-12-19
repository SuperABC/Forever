# 生成 Basic 五把武器的 HUD 界面蓝图(父类主程序的 UWeaponHudWidget，见 Source/Forever/UI/WeaponHudWidget.md)，放在 /Game/Blueprint/UI/Weapon/：
#   WBP_PistolHud   小十字+中心点            WBP_RifleHud    中间留大空隙的十字
#   WBP_ShotgunHud  圆环(散布范围)           WBP_SniperHud   全屏瞄准镜(镜外全黑，镜内细十字+密位点)
#   WBP_CameraHud   四角取景框+中心对焦框，没有弹药/换弹；重写基类的开火回调 OnFire：开火那一帧隐藏手上的相机模型(照片里没有它，
#                   HIDE_FRAMES 帧后恢复)，屏幕全白再渐隐(快门闪白，FLASH_SECONDS 秒)
# 每个 HUD 都有：右上角"弹夹 / 备弹"(右下角是手机)，屏幕中下方的换弹进度条(只在换弹时显示)，准星层(只在瞄准时显示)。
# 圆环、瞄准镜这种曲线图形用纯 Python 写 PNG(不依赖 PIL)，导入成 UI 贴图放在 Texture/ 下；直线准星直接用纯色 Image 控件拼。
# Sample 工程的火箭筒 HUD(Forever_Mod/Sample/UE/Sample/Scripts/make_rpg_hud.py)import 本文件复用 build_hud / write_png / import_texture。
#
# 在主工程编辑器里跑(要用主程序的类和 ForeverTools 模块)，编辑器要关着：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 WEAPONHUD，最后一行 "done ok" 才算成功。可重复跑：已有的蓝图原地重建(控件树和事件图都清空重来)。
import math
import os
import struct
import traceback
import zlib

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = '/Game/Blueprint/UI/Weapon'
PNG_DIR = os.path.normpath(os.path.join(HERE, '..', '..', 'Saved', 'WeaponHud'))
tools = unreal.ForeverBlueprintTools
wtools = unreal.ForeverWidgetTools
M = unreal.MathLibrary
S = unreal.StringLibrary
WHITE = (1.0, 1.0, 1.0, 0.9)
HIDE_FRAMES = 2           # 相机开火后隐藏手上模型的帧数：截屏读的是开火那一帧的画面，那一帧的场景在界面 Tick 之前就提交渲染了，留一帧余量
FLASH_SECONDS = 0.5       # 快门闪白从全白渐隐到透明的时长(秒)


def log(text):
    unreal.log_warning('WEAPONHUD ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


# ---------------- PNG(纯 Python) ----------------
def write_png(path, width, height, pixel):
    """pixel(x, y) -> (r, g, b, a) 0..255。按行压缩写 RGBA8 PNG。"""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(pixel(x, y))
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)
    with open(path, 'wb') as handle:
        handle.write(b'\x89PNG\r\n\x1a\n')
        handle.write(chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)))
        handle.write(chunk(b'IDAT', zlib.compress(bytes(rows), 6)))
        handle.write(chunk(b'IEND', b''))


def coverage(distance, half_width):
    """离线条中心 distance 像素、线半宽 half_width 时的覆盖率(1 像素抗锯齿)。"""
    return max(0.0, min(1.0, half_width + 0.5 - distance))


def import_texture(png_path, folder, name):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', png_path)
    task.set_editor_property('destination_path', folder)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = need(unreal.EditorAssetLibrary.load_asset(folder + '/' + name), 'import ' + name)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)   # UserInterface2D
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property('srgb', True)
    unreal.EditorAssetLibrary.save_asset(folder + '/' + name, only_if_is_dirty=False)
    return texture


# ---------------- 节点图 ----------------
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

    def for_each(self, array):
        node = need(tools.add_for_each_loop(self.bp), 'for each')
        pins = list(tools.get_pins(self.bp, node))          # "引脚名 (in/out, 类型)"
        names = [pin.rsplit(' (', 1)[0] for pin in pins]
        def find(*candidates):
            for name in candidates:
                if name in names:
                    return name
            raise RuntimeError('for each pin %s not in %s' % (candidates, pins))
        self.foreach_pins = {
            'exec': find('Exec', 'execute'), 'array': find('Array'),
            'body': find('LoopBody', 'Loop Body'), 'element': find('Array Element'), 'done': find('Completed')}
        self._apply(node, {self.foreach_pins['array']: array})
        return node

    def chain(self, *steps):
        """按顺序连执行线。每项是节点id(用 then 输出、execute 输入)或 ('节点id', '输出引脚名')；ForEach 节点用 ('foreach', 节点id)。"""
        previous = steps[0]
        for step in steps[1:]:
            source = previous if isinstance(previous, tuple) else (previous, 'then')
            target, target_pin = (step[1], self.foreach_pins['exec']) if isinstance(step, tuple) and step[0] == 'foreach' else \
                ((step[0] if isinstance(step, tuple) else step), 'execute')
            need(tools.connect(self.bp, source[0], source[1], target, target_pin), 'exec link')
            previous = target
        return previous

    def finish(self):
        errors = tools.compile_and_save(self.bp)
        if errors:
            log('compile messages for %s:\n%s' % (self.bp.get_name(), errors))
        need('Error' not in errors, 'compile ' + self.bp.get_name())
        return tools.dump_event_graph(self.bp)


# ---------------- 控件 ----------------
def slot_point(widget, anchor, alignment, position, size=None):
    slot = need(widget.get_editor_property('slot'), 'canvas slot of ' + widget.get_name())
    slot.set_anchors(unreal.Anchors(unreal.Vector2D(*anchor), unreal.Vector2D(*anchor)))
    slot.set_alignment(unreal.Vector2D(*alignment))
    slot.set_position(unreal.Vector2D(*position))
    if size:
        slot.set_auto_size(False)
        slot.set_size(unreal.Vector2D(*size))
    else:
        slot.set_auto_size(True)


def slot_fill(widget):
    """铺满父画布。"""
    slot = need(widget.get_editor_property('slot'), 'canvas slot of ' + widget.get_name())
    slot.set_anchors(unreal.Anchors(unreal.Vector2D(0.0, 0.0), unreal.Vector2D(1.0, 1.0)))
    slot.set_offsets(unreal.Margin(0.0, 0.0, 0.0, 0.0))


def rect(bp, name, parent, center, size, color=WHITE):
    """纯色矩形，中心相对屏幕中心 center(像素)。"""
    image = need(wtools.add_widget(bp, unreal.Image, name, parent), name)
    image.set_editor_property('color_and_opacity', unreal.LinearColor(*color))
    slot_point(image, (0.5, 0.5), (0.5, 0.5), center, size)
    return image


def texture_image(bp, name, parent, texture, size, color=(1.0, 1.0, 1.0, 1.0)):
    image = need(wtools.add_widget(bp, unreal.Image, name, parent), name)
    brush = unreal.SlateBrush()
    brush.set_editor_property('resource_object', texture)
    # UE5.7 的 FSlateBrush::ImageSize 是 FDeprecateSlateVector2D，不收 Vector2D。
    image_size = unreal.DeprecateSlateVector2D()
    image_size.set_editor_property('x', float(size[0]))
    image_size.set_editor_property('y', float(size[1]))
    brush.set_editor_property('image_size', image_size)
    image.set_editor_property('brush', brush)
    image.set_editor_property('color_and_opacity', unreal.LinearColor(*color))
    return image


def cross(bp, parent, gap, length, thickness, dot):
    """四段短线围着中心，中间留 gap 半径的空；dot>0 再加中心点。"""
    offset = gap + length * 0.5
    rect(bp, 'CrossLeft', parent, (-offset, 0.0), (length, thickness))
    rect(bp, 'CrossRight', parent, (offset, 0.0), (length, thickness))
    rect(bp, 'CrossUp', parent, (0.0, -offset), (thickness, length))
    rect(bp, 'CrossDown', parent, (0.0, offset), (thickness, length))
    if dot > 0:
        rect(bp, 'CrossDot', parent, (0.0, 0.0), (dot, dot))


def build_hud(path, crosshair, uses_ammo=True, hide_weapon_on_fire=False, shutter_flash=False):
    """建/重建一个武器 HUD。crosshair(bp, '准星画布名') 往准星画布里加控件。返回节点图文本(核对用)。"""
    parent = need(unreal.load_class(None, '/Script/Forever.WeaponHudWidget'), 'WeaponHudWidget class (run this in the main project)')
    bp = need(wtools.get_or_create_widget_blueprint(path, parent), path)
    wtools.clear_widgets(bp)
    root = need(wtools.add_widget(bp, unreal.CanvasPanel, 'Root', 'None'), 'root')
    root.set_editor_property('visibility', unreal.SlateVisibility.SELF_HIT_TEST_INVISIBLE)

    # 准星层：铺满屏幕的画布，平时收起，瞄准时显示。先加，画在最底下(瞄准镜的黑边不盖住弹药字和进度条)。
    layer = need(wtools.add_widget(bp, unreal.CanvasPanel, 'Crosshair', 'Root'), 'crosshair layer')
    slot_fill(layer)
    layer.set_editor_property('visibility', unreal.SlateVisibility.COLLAPSED)
    crosshair(bp, 'Crosshair')

    if uses_ammo:
        # 右上角"弹夹 / 备弹"(右下角是手机)。
        ammo = need(wtools.add_widget(bp, unreal.TextBlock, 'AmmoText', 'Root'), 'ammo text')
        ammo.set_editor_property('text', '0 / 0')
        font = ammo.get_editor_property('font')
        font.set_editor_property('size', 28)
        ammo.set_editor_property('font', font)
        ammo.set_editor_property('justification', unreal.TextJustify.RIGHT)
        ammo.set_editor_property('shadow_offset', unreal.Vector2D(2.0, 2.0))
        ammo.set_editor_property('shadow_color_and_opacity', unreal.LinearColor(0.0, 0.0, 0.0, 0.8))
        slot_point(ammo, (1.0, 0.0), (1.0, 0.0), (-48.0, 40.0))
        # 换弹进度条：准星下方，只在换弹时显示。
        bar = need(wtools.add_widget(bp, unreal.ProgressBar, 'ReloadBar', 'Root'), 'reload bar')
        bar.set_editor_property('percent', 0.0)
        bar.set_editor_property('fill_color_and_opacity', unreal.LinearColor(1.0, 0.85, 0.3, 1.0))
        bar.set_editor_property('visibility', unreal.SlateVisibility.COLLAPSED)
        slot_point(bar, (0.5, 0.5), (0.5, 0.5), (0.0, 80.0), (200.0, 8.0))
    if shutter_flash:
        # 快门闪白：最后加，盖在最上面；纯白、不挡鼠标，平时不透明度为 0。
        flash = need(wtools.add_widget(bp, unreal.Image, 'Flash', 'Root'), 'flash')
        flash.set_editor_property('color_and_opacity', unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
        flash.set_editor_property('visibility', unreal.SlateVisibility.HIT_TEST_INVISIBLE)
        flash.set_editor_property('render_opacity', 0.0)
        slot_fill(flash)
        need(tools.add_variable(bp, 'FlashAlpha', 'float', '0.0'), 'variable FlashAlpha')
    if hide_weapon_on_fire:
        need(tools.add_variable(bp, 'HideFrames', 'int', '0'), 'variable HideFrames')

    g = Graph(bp)
    tick = g.event('Tick')
    steps = g.sequence(5)
    g.chain(tick, steps)
    widget = unreal.Widget

    # 0) 弹药文字
    if uses_ammo:
        text = g.value(S, 'Concat_StrStr', {
            'A': g.value(S, 'Conv_IntToString', {'InInt': g.value(parent, 'GetCurrentAmmo')}),
            'B': g.value(S, 'Concat_StrStr', {'A': ' / ', 'B': g.value(S, 'Conv_IntToString', {'InInt': g.value(parent, 'GetReserveAmmo')})})})
        g.chain((steps, 'then_0'), g.call(unreal.TextBlock, 'SetText', {
            'self': g.get('AmmoText'), 'InText': g.value(unreal.TextLibrary, 'Conv_StringToText', {'InString': text})}))
        # 1) 换弹进度条
        reloading = g.branch(g.value(parent, 'IsReloading'))
        g.chain((steps, 'then_1'), reloading)
        g.chain((reloading, 'then'),
                g.call(widget, 'SetVisibility', {'self': g.get('ReloadBar'), 'InVisibility': 'HitTestInvisible'}),
                g.call(unreal.ProgressBar, 'SetPercent', {'self': g.get('ReloadBar'), 'InPercent': g.value(parent, 'GetReloadProgress')}))
        g.chain((reloading, 'else'), g.call(widget, 'SetVisibility', {'self': g.get('ReloadBar'), 'InVisibility': 'Collapsed'}))

    # 2) 准星只在瞄准时显示
    aiming = g.branch(g.value(parent, 'IsAiming'))
    g.chain((steps, 'then_2'), aiming)
    g.chain((aiming, 'then'), g.call(widget, 'SetVisibility', {'self': g.get('Crosshair'), 'InVisibility': 'HitTestInvisible'}))
    g.chain((aiming, 'else'), g.call(widget, 'SetVisibility', {'self': g.get('Crosshair'), 'InVisibility': 'Collapsed'}))

    # 3) 相机：开火那一帧隐藏手上那件武器的模型(照片里没有它)，HIDE_FRAMES 帧后恢复。手上的武器是挂在角色根组件上的独立 Actor，
    #    背着的挂在骨骼上(ForeverWeaponVisualComponent)，所以遍历角色挂着的 Actor，挂接父组件是根组件的就是手上那件。
    #    恢复时(帧数到了、界面关掉)把挂着的全部取消隐藏。
    on_fire = g.event('OnFire') if (hide_weapon_on_fire or shutter_flash) else None
    fire_steps = g.sequence(2) if on_fire else None
    if on_fire:
        g.chain(on_fire, fire_steps)
    if hide_weapon_on_fire:
        def toggle(entry, hidden):
            owner = g.value(parent, 'GetOwnerActor')
            valid = g.branch(g.value(unreal.SystemLibrary, 'IsValid', {'Object': owner}))
            attached = g.call(unreal.Actor, 'GetAttachedActors', {'self': owner, 'bResetArray': 'true', 'bRecursivelyIncludeAttachedActors': 'false'})
            loop = g.for_each((attached, 'OutActors'))
            element = (loop, g.foreach_pins['element'])
            g.chain(entry, valid)
            g.chain((valid, 'then'), ('foreach', loop))   # GetAttachedActors 是 const 函数，蓝图里是纯节点，没有执行引脚
            hide_node = g.call(unreal.Actor, 'SetActorHiddenInGame', {'self': element, 'bNewHidden': 'true' if hidden else 'false'})
            if hidden:
                in_hand = g.value(M, 'EqualEqual_ObjectObject', {
                    'A': g.value(unreal.SceneComponent, 'GetAttachParent', {'self': g.value(unreal.Actor, 'K2_GetRootComponent', {'self': element})}),
                    'B': g.value(unreal.Actor, 'K2_GetRootComponent', {'self': owner})})
                pick = g.branch(in_hand)
                g.chain((loop, g.foreach_pins['body']), pick)
                g.chain((pick, 'then'), hide_node)
            else:
                g.chain((loop, g.foreach_pins['body']), hide_node)
        # 开火：记下要隐藏几帧，隐藏手上那件。
        set_frames = g.set('HideFrames', str(HIDE_FRAMES))
        g.chain((fire_steps, 'then_0'), set_frames)
        toggle(set_frames, True)
        # Tick：HideFrames>0 时减 1，减到 0 那一帧全部取消隐藏。
        counting = g.branch(g.value(M, 'Greater_IntInt', {'A': g.get('HideFrames'), 'B': '0'}))
        decrement = g.set('HideFrames', g.value(M, 'Subtract_IntInt', {'A': g.get('HideFrames'), 'B': '1'}))
        done = g.branch(g.value(M, 'EqualEqual_IntInt', {'A': g.get('HideFrames'), 'B': '0'}))
        g.chain((steps, 'then_3'), counting)
        g.chain((counting, 'then'), decrement, done)
        toggle((done, 'then'), False)
        # 界面关掉(切武器、上车)时也恢复，免得隐藏期间切走留下一个隐形的相机。
        toggle(g.event('Destruct'), False)

    # 4) 快门闪白：开火时全白，之后线性渐隐到透明。
    if shutter_flash:
        g.chain((fire_steps, 'then_1'), g.set('FlashAlpha', '1.0'))
        fade = g.set('FlashAlpha', g.value(M, 'FMax', {
            'A': g.value(M, 'Subtract_DoubleDouble', {
                'A': g.get('FlashAlpha'),
                'B': g.value(M, 'Divide_DoubleDouble', {'A': (tick, 'InDeltaTime'), 'B': str(FLASH_SECONDS)})}),
            'B': '0.0'}))
        g.chain((steps, 'then_4'), fade, g.call(widget, 'SetRenderOpacity', {'self': g.get('Flash'), 'InOpacity': g.get('FlashAlpha')}))
    return bp, g.finish()


# ---------------- 五把武器 ----------------
def scope_texture():
    """狙击镜：4096x1024(4:1，放在 ScaleBox 里按填满屏幕缩放，左右多出来的被裁掉)。中心圆半径 490：圆外全黑；
    圆内透明，只有黑色细十字(离中心 0.55R 以外变粗)和沿十字每 0.1R 一个密位点。"""
    width, height, radius = 4096, 1024, 490.0
    cx, cy = width / 2.0, height / 2.0
    path = os.path.join(PNG_DIR, 'T_SniperScope.png')
    def pixel(x, y):
        dx, dy = x + 0.5 - cx, y + 0.5 - cy
        r = math.hypot(dx, dy)
        outside = max(0.0, min(1.0, r - radius + 0.5))
        if outside >= 1.0:
            return (0, 0, 0, 255)
        ink = 0.0
        if r < radius:
            thick = 4.0 if r > radius * 0.55 else 1.0
            ink = max(coverage(abs(dx), thick), coverage(abs(dy), thick))
            for k in range(1, 10):
                d = radius * 0.1 * k
                ink = max(ink, coverage(math.hypot(abs(dx) - d, dy), 3.0), coverage(math.hypot(dx, abs(dy) - d), 3.0))
        a = max(outside, ink * 0.85)
        return (0, 0, 0, int(round(a * 255)))
    write_png(path, width, height, pixel)
    return import_texture(path, ROOT + '/Texture', 'T_SniperScope'), (width, height)


def ring_texture():
    """霰弹枪圆环：256x256，半径 110、线宽 3 的白圈。"""
    size, radius = 256, 110.0
    path = os.path.join(PNG_DIR, 'T_ShotgunRing.png')
    def pixel(x, y):
        r = math.hypot(x + 0.5 - size / 2.0, y + 0.5 - size / 2.0)
        return (255, 255, 255, int(round(coverage(abs(r - radius), 1.5) * 255)))
    write_png(path, size, size, pixel)
    return import_texture(path, ROOT + '/Texture', 'T_ShotgunRing')


def main():
    results = {}

    results['WBP_PistolHud'] = build_hud(ROOT + '/WBP_PistolHud', lambda bp, p: cross(bp, p, gap=5.0, length=8.0, thickness=2.0, dot=2.0))
    results['WBP_RifleHud'] = build_hud(ROOT + '/WBP_RifleHud', lambda bp, p: cross(bp, p, gap=14.0, length=12.0, thickness=2.0, dot=0.0))

    ring = ring_texture()
    def shotgun(bp, p):
        image = texture_image(bp, 'Ring', p, ring, (120.0, 120.0), WHITE)
        slot_point(image, (0.5, 0.5), (0.5, 0.5), (0.0, 0.0), (120.0, 120.0))
        rect(bp, 'CrossDot', p, (0.0, 0.0), (3.0, 3.0))
    results['WBP_ShotgunHud'] = build_hud(ROOT + '/WBP_ShotgunHud', shotgun)

    scope, scope_size = scope_texture()
    def sniper(bp, p):
        box = need(wtools.add_widget(bp, unreal.ScaleBox, 'ScopeBox', p), 'scope box')
        box.set_editor_property('stretch', unreal.Stretch.SCALE_TO_FILL)
        slot_fill(box)
        texture_image(bp, 'Scope', 'ScopeBox', scope, scope_size, (1.0, 1.0, 1.0, 1.0))
    results['WBP_SniperHud'] = build_hud(ROOT + '/WBP_SniperHud', sniper)

    def camera(bp, p):
        # 四角取景框：每个角两段 40x3 的白线，角点在屏幕中心 ±(300, 170)；中间一个 60x40 的对焦框。
        for name, sx, sy in (('TL', -1, -1), ('TR', 1, -1), ('BL', -1, 1), ('BR', 1, 1)):
            x, y = 300.0 * sx, 170.0 * sy
            rect(bp, 'Frame%sH' % name, p, (x - 20.0 * sx, y), (40.0, 3.0))
            rect(bp, 'Frame%sV' % name, p, (x, y - 20.0 * sy), (3.0, 40.0))
        for name, center, size in (('FocusTop', (0.0, -20.0), (60.0, 2.0)), ('FocusBottom', (0.0, 20.0), (60.0, 2.0)),
                                   ('FocusLeft', (-30.0, 0.0), (2.0, 40.0)), ('FocusRight', (30.0, 0.0), (2.0, 40.0))):
            rect(bp, name, p, center, size)
    results['WBP_CameraHud'] = build_hud(ROOT + '/WBP_CameraHud', camera, uses_ammo=False, hide_weapon_on_fire=True, shutter_flash=True)

    for name, (bp, dump) in results.items():
        log('---- %s: %d nodes' % (name, sum(1 for line in dump.splitlines() if line.startswith('['))))
        for line in dump.splitlines():
            log('  ' + line)
        need(unreal.load_class(None, ROOT + '/' + name + '.' + name + '_C'), 'reload ' + name)
        # 引擎自带函数的节点标题是本地化的，只比对引脚名。
        for expected in ('out Crosshair ->', 'in  InVisibility = HitTestInvisible', 'in  InVisibility = Collapsed'):
            need(expected in dump, '%s graph has %r' % (name, expected))
    for name in ('WBP_PistolHud', 'WBP_RifleHud', 'WBP_ShotgunHud', 'WBP_SniperHud'):
        for expected in ('out AmmoText ->', 'out ReloadBar ->', 'in  InPercent <-', 'in  InText <-'):
            need(expected in results[name][1], '%s graph has %r' % (name, expected))
    for expected in ('HideFrames', 'FlashAlpha', 'in  bNewHidden = true', 'in  bNewHidden = false', 'in  InOpacity <-', 'InDeltaTime'):
        need(expected in results['WBP_CameraHud'][1], 'camera graph has %r' % expected)
    log('done ok')


if __name__ == '__main__':
    try:
        main()
    except Exception:
        log('FAILED\n' + traceback.format_exc())
