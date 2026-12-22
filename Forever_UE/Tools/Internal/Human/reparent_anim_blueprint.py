# 把人物动画蓝图 ABP_Unarmed 的父类换成 C++ 的 UForeverCharacterAnimInstance(动画图算完以后在 C++ 里统一修正姿势，见
# Source/Forever/Player/ForeverCharacterAnimInstance.md)。只需要跑一次；已经是这个父类就什么都不做。
# 运行(关掉编辑器，先编好 ForeverEditor)：
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 HUMANABP；最后一行是 "done ok" 才算成功。
import traceback

import unreal

PATH = "/Game/Asset/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"


def log(text):
    unreal.log_warning("HUMANABP " + str(text))


def main():
    bp = unreal.EditorAssetLibrary.load_asset(PATH)
    if bp is None:
        raise RuntimeError("not found: " + PATH)
    want = unreal.ForeverCharacterAnimInstance.static_class()
    lib = unreal.BlueprintEditorLibrary
    if unreal.MathLibrary.class_is_child_of(lib.generated_class(bp), want):
        log("already a child of ForeverCharacterAnimInstance")
    else:
        lib.reparent_blueprint(bp, want)
        lib.compile_blueprint(bp)
        if not unreal.EditorAssetLibrary.save_loaded_asset(bp, False):
            raise RuntimeError("save failed")
        if not unreal.MathLibrary.class_is_child_of(lib.generated_class(bp), want):
            raise RuntimeError("reparent did not take effect")
        log("reparented")
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
