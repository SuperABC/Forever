# 把make_tank_glb.py生成的Saved/TankRig/SK_T34.glb导入成骨骼网格/Sample/T-34-85/Models/SK_T34(2026-12-10)。
# 已存在就原地重新导入(骨架、材质槽、蓝图引用保留)。导入后按槽名把材质指回/Sample/T-34-85/Materials/<槽名>。
#   UnrealEditor-Cmd.exe Sample.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀TANKIMPORT，最后一行"done ok"才算成功。物理资产由make_tank_blueprints.py用ForeverTools建。
import os
import traceback

import unreal

DIR = '/Sample/T-34-85/Models'
NAME = 'SK_T34'
MATERIALS = '/Sample/T-34-85/Materials'
GLB = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'TankRig', NAME + '.glb').replace('\\', '/')
eal = unreal.EditorAssetLibrary


def log(text):
    unreal.log_warning('TANKIMPORT ' + str(text))


def main():
    if not os.path.isfile(GLB):
        raise RuntimeError('missing ' + GLB)
    path = DIR + '/' + NAME
    existing = eal.load_asset(path) if eal.does_asset_exist(path) else None
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    source = unreal.InterchangeManager.create_source_data(GLB)
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    if existing is not None:
        params.set_editor_property('reimport_asset', existing)
        log('reimport onto existing ' + path)
    else:
        pipeline = unreal.InterchangeGenericAssetsPipeline()
        pipeline.set_editor_property('import_offset_uniform_scale', 1.0)
        material_pipeline = pipeline.get_editor_property('material_pipeline')
        material_pipeline.set_editor_property('import_materials', False)
        material_pipeline.get_editor_property('texture_pipeline').set_editor_property('import_textures', False)
        pipeline.get_editor_property('animation_pipeline').set_editor_property('import_animations', False)
        mesh_pipeline = pipeline.get_editor_property('mesh_pipeline')
        mesh_pipeline.set_editor_property('import_static_meshes', False)
        mesh_pipeline.set_editor_property('import_skeletal_meshes', True)
        mesh_pipeline.set_editor_property('create_physics_asset', False)
        params.set_editor_property('override_pipelines', [unreal.SoftObjectPath(pipeline.get_path_name())])
    ok = manager.import_asset(DIR, source, params)
    log('import_asset returned %s' % (ok,))

    mesh = eal.load_asset(path)
    if mesh is None or not isinstance(mesh, unreal.SkeletalMesh):
        found = [str(d.package_name) + ':' + str(d.asset_class_path.asset_name) for d in
                 unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(DIR, recursive=True)]
        raise RuntimeError('no skeletal mesh at %s; assets now in %s: %s' % (path, DIR, found))

    materials = mesh.get_editor_property('materials')
    for i in range(len(materials)):
        m = materials[i]
        slot = str(m.get_editor_property('material_slot_name'))
        want = eal.load_asset(MATERIALS + '/' + slot)
        if want is None:
            log('slot %s: no material asset named like the slot' % slot)
            continue
        m.set_editor_property('material_interface', want)
        materials[i] = m
    mesh.set_editor_property('materials', materials)
    eal.save_loaded_asset(mesh)
    skeleton = mesh.get_editor_property('skeleton')
    if skeleton: eal.save_loaded_asset(skeleton)

    bounds = mesh.get_bounds()
    log('mesh %s skeleton %s bounds x[%.1f,%.1f] y[%.1f,%.1f] z[%.1f,%.1f]' % (
        mesh.get_path_name(), skeleton.get_name() if skeleton else None,
        bounds.origin.x - bounds.box_extent.x, bounds.origin.x + bounds.box_extent.x,
        bounds.origin.y - bounds.box_extent.y, bounds.origin.y + bounds.box_extent.y,
        bounds.origin.z - bounds.box_extent.z, bounds.origin.z + bounds.box_extent.z))
    log('materials ' + ', '.join('%s=%s' % (m.get_editor_property('material_slot_name'),
        m.get_editor_property('material_interface').get_name() if m.get_editor_property('material_interface') else None)
        for m in mesh.get_editor_property('materials')))
    # 骨骼核对：数量和几根关键骨骼的参考姿势(组件空间)。
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    names = [str(n) for n in modifier.get_all_bone_names()]
    log('bones %d: %s ...' % (len(names), names[:8]))
    for bone in ('root', 'turret', 'gun', 'muzzle', 'exhaust_l', 'wheel_l_0', 'wheel_r_6', 'track_l_00', 'track_l_18', 'track_l_36', 'track_r_54'):
        if bone not in names:
            log('bone %s MISSING' % bone)
            continue
        t = modifier.get_bone_transform(bone, True)
        r = t.rotation.rotator()
        log('bone %-12s pos (%.1f, %.1f, %.1f) rot pitch %.1f yaw %.1f roll %.1f' % (
            bone, t.translation.x, t.translation.y, t.translation.z, r.pitch, r.yaw, r.roll))
    log('done ok')


try:
    main()
except Exception:
    log('FAILED\n' + traceback.format_exc())
