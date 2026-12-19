# 给坦克骨骼网格建简单碰撞(2026-12-10)：三个盒体的物理资产/Sample/T-34-85/Models/PA_T34，并设成SK_T34的物理资产。
#   root   车体(含轮子和履带)，参与物理模拟
#   turret 炮塔(主炮以外)，跟随动画：蓝图用SetBoneTransform转炮塔骨骼时碰撞体跟着转
#   gun    炮管，跟随动画
# 盒体尺寸读Saved/TankRig/rig.json的collision(make_tank_glb.py算的，模型坐标、轴对齐)。
#
# 在**主工程**的编辑器里跑(要用主工程的ForeverTools模块；Python改不了物理资产的碰撞体列表)，脚本自己把Sample插件的内容目录挂成/Sample：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 主工程和迷你工程的编辑器都要关着。日志前缀TANKPHYS，最后一行"done ok"才算成功。
import json
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Sample', 'Content')).replace('\\', '/')
RIG = os.path.normpath(os.path.join(HERE, '..', 'Saved', 'TankRig', 'rig.json'))
MESH = '/Sample/T-34-85/Models/SK_T34'
PHYSICS = '/Sample/T-34-85/Models/PA_T34'
FOLLOW_ANIMATION = {'root': False, 'turret': True, 'gun': True}


def log(text):
    unreal.log_warning('TANKPHYS ' + str(text))


def main():
    if not unreal.ForeverAssetTools.mount_content('/Sample/', CONTENT):
        raise RuntimeError('cannot mount ' + CONTENT)
    mesh = unreal.EditorAssetLibrary.load_asset(MESH)
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError('no skeletal mesh at ' + MESH)
    collision = json.load(open(RIG, encoding='utf-8'))['collision']
    boxes = []
    for bone in ('root', 'turret', 'gun'):
        c, h = collision[bone]['center'], collision[bone]['half_extent']
        box = unreal.ForeverBoxBody()
        box.set_editor_property('bone', bone)
        box.set_editor_property('center', unreal.Vector(c[0], c[1], c[2]))
        box.set_editor_property('half_extent', unreal.Vector(h[0], h[1], h[2]))
        box.set_editor_property('follow_animation', FOLLOW_ANIMATION[bone])
        boxes.append(box)
        log('box %-6s center (%.1f, %.1f, %.1f) half extent (%.1f, %.1f, %.1f) follow animation %s' % (bone, c[0], c[1], c[2], h[0], h[1], h[2], FOLLOW_ANIMATION[bone]))
    asset = unreal.ForeverAssetTools.build_box_physics_asset(mesh, PHYSICS, boxes)
    if asset is None:
        raise RuntimeError('build_box_physics_asset failed, see LogForeverTools')
    mesh = unreal.EditorAssetLibrary.load_asset(MESH)
    assigned = mesh.get_editor_property('physics_asset')
    log('physics asset %s, mesh now uses %s' % (asset.get_path_name(), assigned.get_path_name() if assigned else None))
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
