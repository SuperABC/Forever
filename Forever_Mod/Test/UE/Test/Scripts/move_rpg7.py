# 把火箭筒的资产从主工程(/Game)整批搬进 Test 插件(/Test/RPG7)，2026-12-11(火箭筒整套挪到 Test 工程验证外部武器 mod)：
#   /Game/3rdParty/RPG7/*                                  -> /Test/RPG7/*(材质、模型、贴图，子目录照搬)
#   /Game/Asset/Sound/rocket_launch / rocket_explosion / rocket_flight -> /Test/RPG7/Sound/
# 火箭弹蓝图不搬：旧的 BP_RPG7Rocket 父类是已删掉的 C++ 类，新的由 make_rpg_blueprints.py 生成。
# 必须用 rename_assets 整批改名，逐个 rename_asset 会让已存盘的引用丢掉(见 Forever_Mod/README.md"用mod提供载具")。
# 在**主工程**编辑器里跑(资产原来在主工程)，脚本自己把 Test 插件内容目录挂成 /Test，两个编辑器都要关着：
#   UnrealEditor-Cmd.exe <Forever_UE/Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 RPGMOVE，最后一行 "done ok" 才算成功。搬完会删掉 /Game 下留下的重定向器；再跑一次时没有可搬的就直接 done ok。
import os
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CONTENT = os.path.normpath(os.path.join(HERE, '..', 'Plugins', 'Test', 'Content')).replace('\\', '/')
SRC_DIR = '/Game/3rdParty/RPG7'
DST_DIR = '/Test/RPG7'
SOUNDS = ['rocket_launch', 'rocket_explosion', 'rocket_flight']


def log(text):
    unreal.log_warning('RPGMOVE ' + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError('failed: ' + what)
    return condition


def main():
    need(unreal.ForeverAssetTools.mount_content('/Test/', CONTENT), 'mount ' + CONTENT)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([SRC_DIR, '/Game/Asset/Sound', '/Test'], True)

    renames = []
    for data in registry.get_assets_by_path(SRC_DIR, recursive=True):
        if str(data.asset_class_path.asset_name) == 'ObjectRedirector':
            continue
        obj = need(unreal.EditorAssetLibrary.load_asset(str(data.package_name)), 'load ' + str(data.package_name))
        folder = str(data.package_path)
        renames.append(unreal.AssetRenameData(obj, DST_DIR + folder[len(SRC_DIR):], str(data.asset_name)))
    for name in SOUNDS:
        path = '/Game/Asset/Sound/' + name
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            renames.append(unreal.AssetRenameData(unreal.EditorAssetLibrary.load_asset(path), DST_DIR + '/Sound', name))
    for item in renames:
        log('%s -> %s/%s' % (item.asset.get_path_name(), item.new_package_path, item.new_name))
    if renames:
        need(unreal.AssetToolsHelpers.get_asset_tools().rename_assets(renames), 'rename_assets')
    log('moved %d assets' % len(renames))

    # 删掉留在原处的重定向器(火箭弹旧蓝图已删，主工程里没有别的资产引用这些东西)。
    registry.scan_paths_synchronous([SRC_DIR, '/Game/Asset/Sound'], True)
    leftovers = [d for d in registry.get_assets_by_path(SRC_DIR, recursive=True)]
    leftovers += [d for d in registry.get_assets_by_path('/Game/Asset/Sound', recursive=False) if str(d.asset_name) in SOUNDS]
    for data in leftovers:
        need(str(data.asset_class_path.asset_name) == 'ObjectRedirector', 'only redirectors left, found ' + str(data.package_name))
        need(unreal.EditorAssetLibrary.delete_asset(str(data.package_name)), 'delete ' + str(data.package_name))
        log('deleted redirector ' + str(data.package_name))
    if unreal.EditorAssetLibrary.does_directory_exist(SRC_DIR):
        unreal.EditorAssetLibrary.delete_directory(SRC_DIR)

    for path in ('/Test/RPG7/StaticMeshes/SM_RPG7_Launcher', '/Test/RPG7/StaticMeshes/SM_RPG7_Rocket') + tuple('/Test/RPG7/Sound/' + n for n in SOUNDS):
        need(unreal.EditorAssetLibrary.does_asset_exist(path), 'exists ' + path)
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
