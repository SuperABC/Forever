# 把若干蓝图节点里写成文本的内容(引脚默认值)中的一段替换掉，再编译保存(无界面)。
# 用途：挂载路径改名后修节点文本里的资产路径。2026-12-19 Test mod 改名 Sample 后，火箭弹/坦克炮弹蓝图里 ApplyChange 的
# change 参数还写着 "/Test/T-34-85/Effects/BP_ShellExplosion"，爆炸特效和爆炸声找不到资产，就是用它修的。
# 环境变量：
#   BP_PATHS   要改的蓝图，逗号分隔(如 /Sample/RPG7/Actor/BP_RPG7Rocket,/Sample/T-34-85/Actor/BP_TankShell)
#   BP_FROM    要找的文本(如 /Test/)
#   BP_TO      换成的文本(如 /Sample/)
#   MOUNT_SAMPLE=1  先把 Sample 插件的内容目录挂成 /Sample(在主工程编辑器里改 Sample mod 的资产时要)
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 BPTEXT；最后一行 "done ok" 才算成功。依赖编辑器工具 UForeverBlueprintTools::ReplaceInPinDefaults(见 Source/ForeverTools/ForeverTools.md)。
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))


def log(text):
    unreal.log_warning("BPTEXT " + str(text))


def main():
    if os.environ.get("MOUNT_SAMPLE", "") == "1":
        content = os.path.abspath(os.path.join(HERE, "..", "..", "..", "Forever_Mod", "Sample", "UE", "Sample", "Plugins", "Sample", "Content")).replace("\\", "/")
        unreal.ForeverAssetTools.mount_content("/Sample/", content)
    src, dst = os.environ["BP_FROM"], os.environ["BP_TO"]
    for path in [p for p in os.environ["BP_PATHS"].split(",") if p]:
        blueprint = unreal.EditorAssetLibrary.load_asset(path)
        if not blueprint:
            raise RuntimeError("cannot load " + path)
        changed = unreal.ForeverBlueprintTools.replace_in_pin_defaults(blueprint, src, dst)
        if changed:
            errors = unreal.ForeverBlueprintTools.compile_and_save(blueprint)
            if "Error" in errors:
                raise RuntimeError("compile %s: %s" % (path, errors))
        log("%s: %d pins changed" % (path, changed))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
