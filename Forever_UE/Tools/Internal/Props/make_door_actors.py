# 给 import_rigs.py 导入的门骨骼网格建门蓝图(无界面)：/Game/Asset/Basic/Door/Actor/BP_Door_<名字>，父类 ADoorElement
# (Source/Forever/Element/DoorElement.md)。蓝图里只有两项设置：自带的 DoorMesh 用哪个骨骼网格、动画类 DoorNativeAnimInstance
# (C++ 按骨骼名直接算门扇姿势，没有动画蓝图)；触发盒、挡板、按门洞缩放都在基类里。可重复跑(已存在就原地更新)。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 DOORACTOR；最后一行是 "done ok" 才算成功。
import traceback

import unreal

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
MESH = "/Game/Asset/Basic/Door/Mesh/"
ACTOR = "/Game/Asset/Basic/Door/Actor/"


def log(text):
    unreal.log_warning("DOORACTOR " + str(text))


def need(value, what):
    if not value:
        raise RuntimeError("failed: " + what)
    return value


def make(name):
    mesh = need(eal.load_asset(MESH + "SKM_Door_" + name), "mesh SKM_Door_" + name)
    blueprint = need(tools.get_or_create_blueprint(ACTOR + "BP_Door_" + name, unreal.DoorElement), "blueprint BP_Door_" + name)
    door_mesh = need(tools.get_inherited_component(blueprint, "DoorMesh"), "DoorMesh of " + name)
    door_mesh.set_editor_property("skeletal_mesh_asset", mesh)
    door_mesh.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_BLUEPRINT)
    door_mesh.set_editor_property("anim_class", unreal.DoorNativeAnimInstance.static_class())
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile %s: %s" % (name, errors))
    e = mesh.get_bounds().box_extent
    log("BP_Door_%s: %.0f x %.0f x %.0f cm" % (name, e.x * 2, e.y * 2, e.z * 2))


def main():
    names = sorted(a.split("/")[-1].split(".")[0][len("SKM_Door_"):] for a in eal.list_assets(MESH, False, False)
                   if a.split("/")[-1].startswith("SKM_Door_") and not a.split(".")[0].endswith("_Physics"))
    for name in names:
        make(name)
    log("doors %d: %s" % (len(names), ", ".join(names)))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
