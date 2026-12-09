# 把从主工程拷进来的Mohar资产(/Game/3rdParty/Mohar/...)整批搬进Test插件(/Test/Mohar/...)，2026-12-09。
# 用法(迷你工程编辑器关着)：
#   UnrealEditor-Cmd.exe Test.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 前提：主工程Content/3rdParty/Mohar已经原样拷到迷你工程Content/3rdParty/Mohar，
#       MoharBase的父材质Content/Asset/Common/Material/BasicAlign也拷到迷你工程同一路径(它留在/Game下，不进pak，运行时用主程序那份)。
# 必须用rename_assets整批改名，逐个rename_asset会让已存盘的引用丢掉(见Forever_Mod/README.md"用mod提供载具")。
import unreal

SRC = '/Game/3rdParty/Mohar'
DST = '/Test/Mohar'

registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.scan_paths_synchronous([SRC, '/Game/Asset'], True)
assets = registry.get_assets_by_path(SRC, recursive=True)

renames = []
for data in assets:
    package = str(data.package_name)
    folder = str(data.package_path)
    obj = unreal.EditorAssetLibrary.load_asset(package)
    if obj is None:
        unreal.log_error('MOHAR_MOVE cannot load %s' % package)
        continue
    new_folder = DST + folder[len(SRC):]
    renames.append(unreal.AssetRenameData(obj, new_folder, str(data.asset_name)))
    unreal.log('MOHAR_MOVE %s -> %s/%s' % (package, new_folder, data.asset_name))

ok = unreal.AssetToolsHelpers.get_asset_tools().rename_assets(renames)
unreal.log('MOHAR_MOVE rename_assets ok=%s count=%d' % (ok, len(renames)))

# 改名后留下的重定向器修掉、删掉，旧目录清空。
redirectors = [d for d in registry.get_assets_by_path(SRC, recursive=True)]
if redirectors:
    unreal.AssetToolsHelpers.get_asset_tools().fixup_referencers([unreal.EditorAssetLibrary.load_asset(str(d.package_name)) for d in redirectors])
# 注意：rename_assets已经把新包存盘；这里再save_directory会让commandlet在重复存贴图时直接退出(2026-12-09实测)，不要加。
unreal.EditorAssetLibrary.delete_directory('/Game/3rdParty')

# 校验见verify_mohar.py。
