# 把 T_PlayerArrow.png 导入成 /Game/Blueprint/UI/Map/T_PlayerArrow(界面贴图，不生成 mip)。
# 用法(编辑器关着)：UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -nosplash
# WBP_Map 的 PlayerMarker 图片用这张贴图。
import os
import unreal

PNG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'T_PlayerArrow.png')
task = unreal.AssetImportTask()
task.set_editor_property('filename', PNG)
task.set_editor_property('destination_path', '/Game/Blueprint/UI/Map')
task.set_editor_property('destination_name', 'T_PlayerArrow')
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', False)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
tex = unreal.EditorAssetLibrary.load_asset('/Game/Blueprint/UI/Map/T_PlayerArrow')
tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
tex.set_editor_property('never_stream', True)
tex.set_editor_property('srgb', True)
unreal.EditorAssetLibrary.save_asset('/Game/Blueprint/UI/Map/T_PlayerArrow', only_if_is_dirty=False)
unreal.log_warning('PLAYER_ARROW imported %s' % tex.get_path_name())
