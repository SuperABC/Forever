# 市民动画蓝图 ABP_Unarmed 里脚部IK(Control Rig CR_Mannequin_FootIK)那个节点只在网格LOD0运行(LODThreshold=0)。
# 配合运行时按距离强制网格LOD(UForeverPopulaceFrameworkComponent::UpdateCitizenLods：20米内LOD0、外面LOD1；玩家一直LOD0)：
# 远处的市民不做脚部IK(每帧打射线找地面)。2026-12-19，OPTIMIZATION.md 方案B。
# 运行(关掉编辑器)：
#   UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 FOOTIK，最后一行 "done ok" 才算成功。可以重复跑。
import traceback
import unreal

ABP = '/Game/Asset/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed'


def log(text):
    unreal.log_warning('FOOTIK ' + str(text))


try:
    bp = unreal.load_asset(ABP)
    if not bp:
        raise RuntimeError('failed to load ' + ABP)
    tools = unreal.ForeverBlueprintTools
    changed = tools.set_node_property(bp, 'AnimGraphNode_ControlRig', 'LODThreshold', '0')
    log('control rig nodes changed: %d' % changed)
    if changed < 1:
        raise RuntimeError('no AnimGraphNode_ControlRig found in ' + ABP)
    errors = tools.compile_and_save(bp)
    if errors:
        log('compile messages:\n' + errors)
    if 'Error' in errors:
        raise RuntimeError('compile failed')
    log('done ok')
except Exception:
    log('FAILED\n' + traceback.format_exc())
