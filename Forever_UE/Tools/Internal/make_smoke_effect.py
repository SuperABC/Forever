# 生成烟雾弹的烟雾特效(无界面)：
#   /Game/Asset/Basic/Effects/Weapon/NS_SmokeGrenade   Niagara 系统：复制引擎模板 FountainLightweight 后改参数(同 WaterSplash/build_splash_assets.py 的做法)，
#                                                持续喷 18 秒灰白烟，每团慢慢上升、变大、变淡，总共约 26 秒散尽
#   /Game/Asset/Basic/Effects/Weapon/BP_SmokeGrenadeSmoke  特效蓝图(Actor + Niagara 组件，30 秒后自己销毁)，脚本用 spawn_effect 生成
#                                                (Resource/Story/asset_smoke_grenade.script)
# 运行(先关掉编辑器；可重复运行)：UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 SMOKEFX；最后一行是 "done ok" 才算成功。
import os
import sys
import traceback

import unreal

eal = unreal.EditorAssetLibrary
asset_tools = unreal.ForeverAssetTools
tools = unreal.ForeverBlueprintTools
PACKAGE_DIR = "/Game/Asset/Basic/Effects/Weapon"
GREY = 0.78


def log(text):
    unreal.log_warning("SMOKEFX " + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError("failed: " + what)
    return condition


def range_float(low, high):
    return "(Min=%f,Max=%f,Mode=UniformRange,ChannelConstantsAndRanges=(%f,%f))" % (low, high, low, high)


def constant_float(value):
    return "(Min=%f,Max=%f,Mode=UniformConstant,ChannelConstantsAndRanges=(%f))" % (value, value, value)


def constant_vector(x, y, z):
    return "(Min=(X=%f,Y=%f,Z=%f),Max=(X=%f,Y=%f,Z=%f),Mode=NonUniformConstant,ChannelConstantsAndRanges=(%f,%f,%f))" % (x, y, z, x, y, z, x, y, z)


def sprite_size(low, high):
    return "(Min=(X=%f,Y=%f),Max=(X=%f,Y=%f),Mode=UniformRange,ChannelConstantsAndRanges=(%f,%f))" % (low, low, high, high, low, high)


def constant_color(r, g, b, a):
    one = "(R=%f,G=%f,B=%f,A=%f)" % (r, g, b, a)
    return "(Values=(%s,%s),Mode=NonUniformConstant,ChannelConstantsAndRanges=(%f,%f,%f,%f))" % (one, one, r, g, b, a)


def spawn_rate(rate):
    return "((Type=Rate,Rate=(Min=%f,Max=%f,ChannelConstantsAndRanges=(%f))))" % (rate, rate, rate)


def once(duration):
    return "(LoopBehavior=Once,LoopDuration=(Min=%f,Max=%f,Mode=UniformConstant,ChannelConstantsAndRanges=(%f)))" % (duration, duration, duration)


def size_curve(start, end, samples=8):
    values = [start + (end - start) * (1.0 - (1.0 - k / (samples - 1.0)) ** 2) for k in range(samples)]
    lut = ",".join("(X=%f,Y=%f)" % (v, v) for v in values)
    keys = ",".join("(Time=%f,Value=%f)" % (k / (samples - 1.0), v) for k, v in enumerate(values))
    return "(Values=(%s),ValuesTimeRange=(X=0.0,Y=1.0),Mode=UniformCurve,ChannelCurves=((Keys=(%s))))" % (lut, keys)


SMOKE = [
    ("NiagaraStatelessEmitter", "EmitterState", once(18.0)),
    ("NiagaraStatelessEmitter", "SpawnInfos", spawn_rate(12.0)),
    ("NiagaraStatelessModule_InitializeParticle", "LifetimeDistribution", range_float(6.0, 8.5)),
    ("NiagaraStatelessModule_InitializeParticle", "SpriteSizeDistribution", sprite_size(110.0, 190.0)),
    ("NiagaraStatelessModule_InitializeParticle", "ColorDistribution", constant_color(GREY, GREY, GREY * 1.03, 0.4)),
    ("NiagaraStatelessModule_AddVelocity", "ConeVelocityDistribution", range_float(60.0, 190.0)),
    ("NiagaraStatelessModule_AddVelocity", "ConeAngle", "75.0"),
    ("NiagaraStatelessModule_AddVelocity", "ConeRotation", "(Pitch=0.000000,Yaw=0.000000,Roll=0.000000)"),
    ("NiagaraStatelessModule_GravityForce", "GravityDistribution", constant_vector(0.0, 0.0, 12.0)),   # 热烟略微上浮
    ("NiagaraStatelessModule_Drag", "DragDistribution", constant_float(0.9)),
    ("NiagaraStatelessModule_ScaleSpriteSize", "ScaleDistribution", size_curve(0.5, 3.4)),
    ("NiagaraStatelessModule_ScaleSpriteSize", "bModuleEnabled", "True"),
]


def main():
    eal.make_directory(PACKAGE_DIR)
    path = PACKAGE_DIR + "/NS_SmokeGrenade"
    if not eal.does_asset_exist(path):
        need(eal.duplicate_asset("/Niagara/DefaultAssets/Templates/Systems/FountainLightweight", path), "duplicate template")
        eal.save_asset(path, only_if_is_dirty=False)
    system = need(eal.load_asset(path), "load " + path)
    for class_name, prop, value in SMOKE:
        found = [entry for entry in asset_tools.list_subobjects(system, class_name) if entry.endswith("(%s)" % class_name)]
        need(len(found) == 1, "exactly one %s (found %d)" % (class_name, len(found)))
        need(asset_tools.set_subobject_property(system, found[0].rsplit(" (", 1)[0], prop, value), "set %s.%s" % (class_name, prop))
    eal.save_asset(path, only_if_is_dirty=False)

    blueprint = need(tools.get_or_create_blueprint(PACKAGE_DIR + "/BP_SmokeGrenadeSmoke", unreal.Actor), "blueprint")
    smoke = need(tools.add_component(blueprint, unreal.NiagaraComponent, "Smoke", "None", "None"), "Smoke component")
    smoke.set_editor_property("asset", system)
    smoke.set_editor_property("auto_activate", True)
    cdo = unreal.get_default_object(blueprint.generated_class())
    cdo.set_editor_property("initial_life_span", 30.0)
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile: " + errors)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED\n" + traceback.format_exc())
