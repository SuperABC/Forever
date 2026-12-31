# 生成火箭筒(weapon_rpg，Sample mod)的 HUD 界面蓝图 /Sample/UI/WBP_RpgHud(2026-12-11)，验证外部 mod 的武器 HUD。
# 父类是主程序的 UWeaponHudWidget；弹药文字/换弹进度条/准星只在瞄准时显示，这些都复用主工程的
# Forever_UE/Tools/Internal/make_weapon_huds.py(build_hud、write_png、import_texture)，这里只画火箭筒自己的准星：
# 一张 256x256 的贴图，中间一个 V 形瞄准标记，下面三条越来越短的测距刻度线(估计远处目标要往上抬多少)。
#
# 在**主工程**编辑器里跑(要用主程序的类和 ForeverTools 模块)，脚本自己把 Sample 插件内容目录挂成 /Sample，两个编辑器都要关着：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 WEAPONHUD(用的是 make_weapon_huds 的 log)，最后一行 "rpg hud done ok" 才算成功。
import os
import sys
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Sample', 'Content')).replace('\\', '/')
MAIN_TOOLS = os.path.normpath(os.path.join(HERE, '..', '..', '..', '..', '..', 'Forever_UE', 'Tools', 'Internal'))
sys.path.insert(0, MAIN_TOOLS)
import make_weapon_huds as hud   # noqa: E402

ROOT = '/Sample/UI'
TEXTURE_ROOT = '/Sample/Texture'
PNG = os.path.normpath(os.path.join(HERE, '..', 'Saved', 'RpgHud', 'T_RpgReticle.png'))


def reticle_texture():
    size = 256
    c = size / 2.0

    def segment(px, py, ax, ay, bx, by):
        """点到线段的距离。"""
        dx, dy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
        return ((px - ax - t * dx) ** 2 + (py - ay - t * dy) ** 2) ** 0.5

    def pixel(x, y):
        px, py = x + 0.5 - c, y + 0.5 - c   # y 向下为正
        ink = 0.0
        # V 形：两条斜线在中心下方 2 像素汇合，往左上、右上各伸 16 像素(45 度)。
        for sign in (-1.0, 1.0):
            ink = max(ink, hud.coverage(segment(px, py, 0.0, 2.0, sign * 16.0, -14.0), 1.2))
        # 测距刻度：中心下方 24/44/64 像素，宽 40/28/16，线宽 2。
        for depth, width in ((24.0, 40.0), (44.0, 28.0), (64.0, 16.0)):
            if abs(px) <= width / 2.0:
                ink = max(ink, hud.coverage(abs(py - depth), 1.0))
        return (255, 255, 255, int(round(ink * 255)))

    hud.write_png(PNG, size, size, pixel)
    return hud.import_texture(PNG, TEXTURE_ROOT, 'T_RpgReticle')


def main():
    hud.need(unreal.ForeverAssetTools.mount_content('/Sample/', CONTENT), 'mount ' + CONTENT)
    reticle = reticle_texture()

    def crosshair(bp, parent):
        image = hud.texture_image(bp, 'Reticle', parent, reticle, (256.0, 256.0), hud.WHITE)
        hud.slot_point(image, (0.5, 0.5), (0.5, 0.5), (0.0, 0.0), (256.0, 256.0))

    bp, dump = hud.build_hud(ROOT + '/WBP_RpgHud', crosshair)
    for line in dump.splitlines():
        hud.log('  ' + line)
    hud.need(unreal.load_class(None, ROOT + '/WBP_RpgHud.WBP_RpgHud_C'), 'reload WBP_RpgHud')
    for expected in ('out Crosshair ->', 'out AmmoText ->', 'in  InPercent <-'):
        hud.need(expected in dump, 'rpg hud graph has %r' % expected)
    hud.log('rpg hud done ok')


try:
    main()
except Exception:
    hud.log('FAILED\n' + traceback.format_exc())
