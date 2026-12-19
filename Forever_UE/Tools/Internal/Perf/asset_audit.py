# UE 无界面 Python：审计 /Game 下的贴图、静态网格、骨骼网格、材质、声音，写成 csv。只读，不保存任何资产。
import unreal, os, csv, traceback

OUT = os.environ.get('FOREVER_AUDIT_OUT', r'C:\Workspace\UE5\Projects\Forever\Forever_UE\Saved\PerfBaseline\asset_audit')
os.makedirs(OUT, exist_ok=True)

def log(msg):
    unreal.log_warning('AUDIT ' + str(msg))

def prop(obj, name, default=''):
    try:
        return obj.get_editor_property(name)
    except Exception:
        return default

def tag(ad, name):
    try:
        v = ad.get_tag_value(name)
        return '' if v is None else str(v)
    except Exception:
        return ''

def disk_size(package_name):
    try:
        for ext in ('.uasset', '.umap'):
            p = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + package_name[len('/Game/'):] + ext
            if os.path.exists(p):
                size = os.path.getsize(p)
                for extra in ('.uexp', '.ubulk'):
                    q = p[:-len(ext)] + extra
                    if os.path.exists(q): size += os.path.getsize(q)
                return size
    except Exception:
        pass
    return 0

registry = unreal.AssetRegistryHelpers.get_asset_registry()
assets = registry.get_assets_by_path('/Game', recursive=True)
by_class = {}
for ad in assets:
    by_class.setdefault(str(ad.asset_class_path.asset_name), []).append(ad)
log('classes: ' + ', '.join('%s=%d' % (k, len(v)) for k, v in sorted(by_class.items(), key=lambda x: -len(x[1]))))

def write(name, header, rows):
    with open(os.path.join(OUT, name), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)
    log('%s: %d rows' % (name, len(rows)))

# ---- 贴图
rows = []
ONLY_MESH = os.environ.get('FOREVER_AUDIT_ONLY_MESH') == '1'
for cls in (() if ONLY_MESH else ('Texture2D', 'TextureCube', 'Texture2DArray', 'VolumeTexture', 'TextureRenderTarget2D')):
    for ad in by_class.get(cls, []):
        try:
            t = ad.get_asset()
            sx = sy = 0
            try:
                sx = t.blueprint_get_size_x(); sy = t.blueprint_get_size_y()
            except Exception:
                pass
            rows.append([str(ad.package_name), cls, sx, sy, tag(ad, 'Dimensions'), tag(ad, 'Format'), str(prop(t, 'compression_settings')), str(prop(t, 'lod_group')),
                         prop(t, 'srgb'), prop(t, 'never_stream'), str(prop(t, 'mip_gen_settings')), prop(t, 'max_texture_size'), prop(t, 'lod_bias'),
                         prop(t, 'virtual_texture_streaming'), tag(ad, 'HasAlphaChannel'), disk_size(str(ad.package_name))])
        except Exception:
            log('texture failed ' + str(ad.package_name) + ' ' + traceback.format_exc())
write('textures.csv', ['package', 'class', 'size_x', 'size_y', 'dimensions_tag', 'format_tag', 'compression', 'lod_group', 'srgb', 'never_stream', 'mip_gen',
                       'max_texture_size', 'lod_bias', 'virtual_texture', 'has_alpha', 'disk_bytes'], rows)

# ---- 静态网格
rows = []
for ad in by_class.get('StaticMesh', []):
    try:
        m = ad.get_asset()
        lods = m.get_num_lods()
        tris = m.get_num_triangles(0) if lods > 0 else 0
        ns = prop(m, 'nanite_settings', None)
        bounds = m.get_bounds()
        ext = bounds.box_extent
        body = prop(m, 'body_setup', None)
        boxes = spheres = capsules = convexes = 0
        trace_flag = ''
        if body:
            trace_flag = str(prop(body, 'collision_trace_flag'))
            agg = prop(body, 'agg_geom', None)
            if agg:
                def cnt(n):
                    try: return len(agg.get_editor_property(n))
                    except Exception: return -1
                boxes = cnt('box_elems'); spheres = cnt('sphere_elems'); capsules = cnt('sphyl_elems'); convexes = cnt('convex_elems')
        df_scale = ''
        gen_df = ''
        try:
            bs = unreal.EditorStaticMeshLibrary.get_lod_build_settings(m, 0)
            df_scale = bs.distance_field_resolution_scale
        except Exception:
            pass
        gen_df = prop(m, 'generate_mesh_distance_field')
        sections = 0
        try:
            sections = m.get_num_sections(0)
        except Exception:
            pass
        rows.append([str(ad.package_name), tris, lods, sections, len(m.static_materials),
                     ns.enabled if ns else '', getattr(ns, 'fallback_percent_triangles', '') if ns else '', getattr(ns, 'keep_percent_triangles', '') if ns else '',
                     getattr(ns, 'fallback_relative_error', '') if ns else '', tag(ad, 'NaniteTriangles'), tag(ad, 'NaniteVertices'), tag(ad, 'Vertices'),
                     tag(ad, 'EstNaniteCompressedSize'), tag(ad, 'EstCompressedSize'), tag(ad, 'EstTotalCompressedSize'), tag(ad, 'DistanceFieldSize'),
                     round(ext.x * 2, 1), round(ext.y * 2, 1), round(ext.z * 2, 1), trace_flag, boxes, spheres, capsules, convexes, gen_df, df_scale,
                     prop(m, 'light_map_resolution'), disk_size(str(ad.package_name))])
    except Exception:
        log('mesh failed ' + str(ad.package_name) + ' ' + traceback.format_exc())
write('static_meshes.csv', ['package', 'tris_lod0', 'lods', 'sections', 'material_slots', 'nanite', 'fallback_percent', 'keep_percent', 'fallback_rel_error',
                            'nanite_tris_tag', 'nanite_verts_tag', 'verts_tag', 'est_nanite_compressed', 'est_compressed', 'est_total_compressed', 'distance_field_size',
                            'size_x_cm', 'size_y_cm', 'size_z_cm', 'collision_trace_flag', 'boxes', 'spheres', 'capsules', 'convexes', 'generate_df', 'df_res_scale',
                            'lightmap_res', 'disk_bytes'], rows)

# ---- 骨骼网格
rows = []
for ad in by_class.get('SkeletalMesh', []):
    try:
        m = ad.get_asset()
        lod_info = prop(m, 'lod_info', [])
        rows.append([str(ad.package_name), tag(ad, 'Triangles'), tag(ad, 'Vertices'), tag(ad, 'Bones'), tag(ad, 'LODs') or len(lod_info), len(prop(m, 'materials', [])),
                     tag(ad, 'MorphTargets'), disk_size(str(ad.package_name))])
    except Exception:
        log('skm failed ' + str(ad.package_name) + ' ' + traceback.format_exc())
write('skeletal_meshes.csv', ['package', 'triangles', 'vertices', 'bones', 'lods', 'materials', 'morph_targets', 'disk_bytes'], rows)

# ---- 材质
rows = []
for ad in by_class.get('Material', []):
    try:
        m = ad.get_asset()
        st = None
        try:
            st = unreal.MaterialEditingLibrary.get_statistics(m)
        except Exception:
            pass
        rows.append([str(ad.package_name), str(prop(m, 'material_domain')), str(prop(m, 'blend_mode')), str(prop(m, 'shading_model')), prop(m, 'two_sided'),
                     prop(m, 'used_with_nanite'), prop(m, 'used_with_instanced_static_meshes'), prop(m, 'used_with_skeletal_mesh'),
                     prop(m, 'dithered_lod_transition'), prop(m, 'fully_rough'), prop(m, 'use_material_attributes'),
                     st.num_pixel_shader_instructions if st else '', st.num_vertex_shader_instructions if st else '', st.num_samplers if st else '',
                     st.num_pixel_texture_samples if st else '', st.num_vertex_texture_samples if st else '', st.num_virtual_texture_samples if st else '',
                     disk_size(str(ad.package_name))])
    except Exception:
        log('material failed ' + str(ad.package_name) + ' ' + traceback.format_exc())
write('materials.csv', ['package', 'domain', 'blend_mode', 'shading_model', 'two_sided', 'used_with_nanite', 'used_with_ism', 'used_with_skeletal', 'dithered_lod',
                        'fully_rough', 'material_attributes', 'ps_instructions', 'vs_instructions', 'samplers', 'ps_texture_samples', 'vs_texture_samples',
                        'vt_samples', 'disk_bytes'], rows)

rows = []
for ad in by_class.get('MaterialInstanceConstant', []):
    try:
        m = ad.get_asset()
        parent = prop(m, 'parent', None)
        base = m.get_base_material() if hasattr(m, 'get_base_material') else None
        rows.append([str(ad.package_name), parent.get_path_name() if parent else '', base.get_path_name() if base else '',
                     len(prop(m, 'texture_parameter_values', [])), len(prop(m, 'scalar_parameter_values', [])), len(prop(m, 'vector_parameter_values', []))])
    except Exception:
        log('mi failed ' + str(ad.package_name) + ' ' + traceback.format_exc())
write('material_instances.csv', ['package', 'parent', 'base_material', 'texture_params', 'scalar_params', 'vector_params'], rows)

# ---- 声音
rows = []
for ad in by_class.get('SoundWave', []):
    try:
        s = ad.get_asset()
        rows.append([str(ad.package_name), prop(s, 'duration'), prop(s, 'sample_rate'), prop(s, 'num_channels'), str(prop(s, 'loading_behavior')),
                     str(prop(s, 'sound_asset_compression_type')), prop(s, 'streaming'), disk_size(str(ad.package_name))])
    except Exception:
        log('sound failed ' + str(ad.package_name) + ' ' + traceback.format_exc())
write('sounds.csv', ['package', 'duration', 'sample_rate', 'channels', 'loading_behavior', 'compression_type', 'streaming', 'disk_bytes'], rows)

# ---- 其它类只记数量和磁盘大小
rows = []
for cls, lst in by_class.items():
    total = sum(disk_size(str(ad.package_name)) for ad in lst)
    rows.append([cls, len(lst), total])
rows.sort(key=lambda r: -r[2])
write('classes.csv', ['class', 'count', 'disk_bytes'], rows)
log('DONE')
