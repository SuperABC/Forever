# 坦克(T-34-85)资产整理第1步：把Plugins/Sample/Content/T-34-85/Models下所有静态网格导出成FBX，
# 并把演示地图Overview里每个静态网格Actor的摆放(网格名+世界变换)导出成JSON，供make_tank_glb.py重新拼装(2026-12-10)。
# 输出目录：<迷你工程>/Saved/TankRig/ (不进git)。只读资产，不改任何东西。
#   UnrealEditor-Cmd.exe Sample.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 命令行里print不显示，日志用unreal.log_warning，前缀TANKEXPORT；最后一行"done ok"才算成功。
import json
import os
import traceback

import unreal

SRC = '/Sample/T-34-85'
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'TankRig').replace('\\', '/')


def log(text):
    unreal.log_warning('TANKEXPORT ' + str(text))


def main():
    os.makedirs(OUT, exist_ok=True)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([SRC], True)
    meshes = []
    for data in registry.get_assets_by_path(SRC + '/Models', recursive=True):
        mesh = unreal.EditorAssetLibrary.load_asset(str(data.package_name))
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        name = str(data.asset_name)
        task = unreal.AssetExportTask()
        task.object = mesh
        task.filename = OUT + '/' + name + '.fbx'
        task.automated = True
        task.prompt = False
        task.replace_identical = True
        options = unreal.FbxExportOption()
        options.set_editor_property('ascii', False)
        options.set_editor_property('collision', False)
        options.set_editor_property('level_of_detail', False)
        options.set_editor_property('vertex_color', False)
        task.options = options
        ok = unreal.Exporter.run_asset_export_task(task)
        bounds = mesh.get_bounds()
        slots = [str(m.get_editor_property('material_slot_name')) + '=' +
                 (m.get_editor_property('material_interface').get_name() if m.get_editor_property('material_interface') else 'None')
                 for m in mesh.static_materials]
        info = {
            'name': name, 'exported': bool(ok),
            'triangles': mesh.get_num_triangles(0), 'vertices': mesh.get_num_vertices(0),
            'origin': [bounds.origin.x, bounds.origin.y, bounds.origin.z],
            'extent': [bounds.box_extent.x, bounds.box_extent.y, bounds.box_extent.z],
            'slots': slots,
        }
        meshes.append(info)
        log('mesh %s ok=%s tris=%d origin=(%.1f,%.1f,%.1f) extent=(%.1f,%.1f,%.1f) slots=%s' % (
            name, ok, info['triangles'], *info['origin'], *info['extent'], slots))

    # 演示地图里的摆放。
    actors = []
    level_path = SRC + '/Map/Overview'
    if unreal.EditorAssetLibrary.does_asset_exist(level_path):
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(level_path)
        for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
            for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
                mesh = comp.get_editor_property('static_mesh')
                if mesh is None or not mesh.get_path_name().startswith(SRC):
                    continue
                t = comp.get_world_transform()
                rot = t.rotation.rotator()
                parent = actor.get_attach_parent_actor()
                entry = {
                    'actor': actor.get_actor_label(), 'parent': parent.get_actor_label() if parent else '',
                    'mesh': mesh.get_name(),
                    'location': [t.translation.x, t.translation.y, t.translation.z],
                    'rotation': [rot.pitch, rot.yaw, rot.roll],
                    'quat': [t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w],
                    'scale': [t.scale3d.x, t.scale3d.y, t.scale3d.z],
                }
                actors.append(entry)
                log('actor %s parent=%s mesh=%s loc=(%.1f,%.1f,%.1f) rot=(%.1f,%.1f,%.1f) scale=(%.2f,%.2f,%.2f)' % (
                    entry['actor'], entry['parent'], entry['mesh'], *entry['location'], *entry['rotation'], *entry['scale']))
    else:
        log('no Overview map')

    with open(OUT + '/parts.json', 'w', encoding='utf-8') as fp:
        json.dump({'meshes': meshes, 'actors': actors}, fp, indent=1)
    log('wrote %s (%d meshes, %d placed components)' % (OUT + '/parts.json', len(meshes), len(actors)))
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
