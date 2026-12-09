# 只读校验Test插件里的Mohar资产引用(2026-12-09)：网格的材质槽、MoharBase的父材质和贴图参数、各材质的依赖包。
#   UnrealEditor-Cmd.exe Test.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -nosplash
import unreal

DST = '/Test/Mohar'
registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.scan_paths_synchronous([DST, '/Game'], True)
for d in registry.get_assets_by_path(DST, recursive=True):
    unreal.log('MOHAR_CHECK asset %s (%s)' % (d.package_name, d.asset_class_path.asset_name))
unreal.log('MOHAR_CHECK leftover under /Game/3rdParty: %d' % len(registry.get_assets_by_path('/Game/3rdParty', recursive=True)))
opts = unreal.AssetRegistryDependencyOptions()
for d in registry.get_assets_by_path(DST, recursive=True):
    deps = registry.get_dependencies(d.package_name, opts) or []
    unreal.log('MOHAR_CHECK deps %s -> %s' % (d.package_name, sorted(str(x) for x in deps if not str(x).startswith('/Script'))))
mesh = unreal.EditorAssetLibrary.load_asset(DST + '/StaticMeshes/mohar')
for i, m in enumerate(mesh.static_materials):
    unreal.log('MOHAR_CHECK mesh slot %d -> %s' % (i, m.material_interface.get_path_name() if m.material_interface else None))
base = unreal.EditorAssetLibrary.load_asset(DST + '/Materials/MoharBase')
parent = base.get_editor_property('parent')
unreal.log('MOHAR_CHECK MoharBase parent -> %s' % (parent.get_path_name() if parent else None))
for p in base.get_editor_property('texture_parameter_values'):
    unreal.log('MOHAR_CHECK MoharBase %s -> %s' % (p.parameter_info.name, p.parameter_value.get_path_name() if p.parameter_value else None))
