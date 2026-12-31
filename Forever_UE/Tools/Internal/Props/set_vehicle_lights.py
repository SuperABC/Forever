# 主程序自己的车灯光源参数(无界面)：遍历载具蓝图(/Game/Asset/Basic/Vehicle/Actor)里的所有局部光源组件(也扫 /Game/Asset/Core/Roadnet/Lamp，
# 但路灯的真光源是 ALampElement 运行时建的，蓝图里通常没有)：
#   - 衰减半径超过 MAX_RADIUS 的缩到 MAX_RADIUS(2026-12-19 用户定：光照距离可以调小，但远处的车也保留真实光源)；
#   - 间接光强度设 0：不进 Lumen 全局光照(灯不再把墙面、天花板打出反弹光，Lumen 的屏幕探针和辐射度少算这些灯)。
#     运行时 AVehicleElement::BeginPlay 也会对所有载具(含 mod 的)再设一次；mod 车的半径由作者自己定，这个脚本不管。
# make_vehicle_actors.py 建/更新载具蓝图时也调 apply()，新车自动带上这两项。见仓库根目录 OPTIMIZATION.md 第 0.2 节方案 D。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 VEHICLELIGHT；最后一行是 "done ok" 才算成功。可重复跑。
import traceback

import unreal

MAX_RADIUS = 1800.0
FOLDERS = ["/Game/Asset/Basic/Vehicle/Actor", "/Game/Asset/Core/Roadnet/Lamp"]

eal = unreal.EditorAssetLibrary


def log(text):
    unreal.log_warning("VEHICLELIGHT " + str(text))


def light_templates(blueprint):
    """蓝图自己的组件模板里所有局部光源(点光/聚光)。"""
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    result = []
    for handle in sds.k2_gather_subobject_data_for_blueprint(blueprint):
        obj = lib.get_object(lib.get_data(handle))
        if isinstance(obj, unreal.LocalLightComponent):
            result.append(obj)
    return result


def apply(blueprint):
    """改好返回改了几盏灯(0 表示没有光源组件)，不编译不保存。"""
    lights = light_templates(blueprint)
    for light in lights:
        if light.get_editor_property("attenuation_radius") > MAX_RADIUS:
            light.set_editor_property("attenuation_radius", MAX_RADIUS)
        light.set_editor_property("indirect_lighting_intensity", 0.0)
    return len(lights)


def main():
    tools = unreal.ForeverBlueprintTools
    total = 0
    for folder in FOLDERS:
        for path in eal.list_assets(folder, True, False):
            if str(eal.find_asset_data(path).asset_class_path.asset_name) != "Blueprint":
                continue
            blueprint = eal.load_asset(path)
            n = apply(blueprint)
            if n == 0:
                continue
            errors = tools.compile_and_save(blueprint)
            if "Error" in errors:
                raise RuntimeError("compile %s: %s" % (path, errors))
            total += n
            log("%s: %d lights" % (path.split(".")[0], n))
    log("lights %d" % total)
    log("done ok")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        log("FAILED " + traceback.format_exc())
