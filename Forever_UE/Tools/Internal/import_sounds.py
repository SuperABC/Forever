# 把Tools/Internal/SoundGen/out下的合成音效(wav)导入成UE资产：/Game/Asset/Core/Sound/<名字>(SoundWave)。
# 脚本里的sound_effect和火箭弹的flightSoundPath引用的都是这些UE资产路径，游戏里不读磁盘文件。
# 先跑Tools/Internal/SoundGen/soundgen.py生成wav，再运行(关掉打开着的编辑器；可重复运行，已存在则覆盖)：
#   UnrealEditor-Cmd.exe Forever.uproject -run=pythonscript -script=Tools/Internal/import_sounds.py -unattended -AllowCommandletAudio
# (不带-AllowCommandletAudio导入会因为找不到BINKA解码器在ensure处崩掉)
# 注意：命令行里print不显示，日志用unreal.log_warning。
import os
import unreal

PACKAGE_DIR = "/Game/Asset/Core/Sound"
SOURCE_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "SoundGen", "out")
# 要导入的音效；LOOPING里的在导入后打开循环(火箭弹飞行音、天气环境音、在水里活动的声音)。
SOUNDS = ["pistol", "rifle", "shotgun", "sniper", "camera", "grenade", "smoke",
          "rocket_launch", "rocket_flight", "rocket_explosion", "glass_break",
          "weather_rain_light", "weather_rain_heavy", "weather_wind", "weather_snow",
          "thunder_near_1", "thunder_near_2", "thunder_far_1", "thunder_far_2",
          "water_splash_small_1", "water_splash_small_2",
          "water_bullet_1", "water_bullet_2", "water_splash_medium_1", "water_splash_medium_2",
          "water_splash_large_1", "water_splash_large_2", "water_blast_1",
          "water_dive_1", "water_surface_1", "water_wade_loop", "water_swim_loop", "water_wash_loop"]
# 只导其中几个：环境变量 SOUNDS_ONLY=<名字,...>(不设=全部)。
_only = [x for x in os.environ.get("SOUNDS_ONLY", "").split(",") if x]
if _only:
    SOUNDS = [x for x in SOUNDS if x in _only]
# 天气环境音(雨/风/雪)是双声道的无缝循环，由UForeverWeatherFrameworkComponent按天气调音量播放。
# 涉水/游泳/船行(water_*_loop)是单声道的无缝循环，由UForeverSplashFrameworkComponent放在人或船身上、跟着速度调音量。
LOOPING = {"rocket_flight", "weather_rain_light", "weather_rain_heavy", "weather_wind", "weather_snow",
           "water_wade_loop", "water_swim_loop", "water_wash_loop"}
# 音量调到0也照常往下放(引擎默认会把听不见的循环声停掉、再响时从头放)：水声是跟着手脚的动作一起一伏的，
# 两次划水之间本来就有一两秒没声，每次都从头起会掐掉起音。
KEEP_PLAYING = {"water_wade_loop", "water_swim_loop", "water_wash_loop"}

unreal.EditorAssetLibrary.make_directory(PACKAGE_DIR)
tasks = []
for name in SOUNDS:
    source = os.path.join(SOURCE_DIR, name + ".wav")
    if not os.path.exists(source):
        raise RuntimeError("找不到 " + source + "：先跑Tools/Internal/SoundGen/soundgen.py")
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", PACKAGE_DIR)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for name in SOUNDS:
    path = PACKAGE_DIR + "/" + name
    wave = unreal.EditorAssetLibrary.load_asset(path)
    if wave is None:
        raise RuntimeError("导入失败: " + path)
    wave.set_editor_property("looping", name in LOOPING)
    if name in KEEP_PLAYING:
        wave.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log_warning("IMPORTSOUND saved " + path)
