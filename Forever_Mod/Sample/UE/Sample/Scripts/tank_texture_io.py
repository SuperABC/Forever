# 坦克贴图降采样的UE侧(2026-12-10)，由downsample_tank_textures.py调用，不要单独跑。
# 环境变量TANK_TEX_STEP：
#   export  把/Sample/T-34-85/Textures下每张贴图的原图导出成PNG到Saved/TankRig/tex/，并把贴图设置记到settings.json
#   import  把Saved/TankRig/tex_small/下缩小后的PNG重新导入到同名资产上(引用不变)，导入后把贴图设置恢复成settings.json记的
# 日志前缀TANKTEX，最后一行"done ok"才算成功。
import json
import os
import traceback

import unreal

SRC = '/Sample/T-34-85/Textures'
RIG = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'TankRig').replace('\\', '/')
SETTINGS = ('srgb', 'compression_settings', 'lod_group', 'mip_gen_settings', 'filter', 'never_stream', 'flip_green_channel',
            'address_x', 'address_y', 'max_texture_size', 'lod_bias')
eal = unreal.EditorAssetLibrary


def log(text):
    unreal.log_warning('TANKTEX ' + str(text))


def textures():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([SRC], True)
    out = []
    for data in registry.get_assets_by_path(SRC, recursive=False):
        tex = eal.load_asset(str(data.package_name))
        if isinstance(tex, unreal.Texture2D): out.append((str(data.asset_name), tex))
    return out


def source_size(tex):
    return tex.blueprint_get_size_x(), tex.blueprint_get_size_y()


def do_export():
    os.makedirs(RIG + '/tex', exist_ok=True)
    table = {}
    for name, tex in textures():
        task = unreal.AssetExportTask()
        task.object = tex
        task.filename = RIG + '/tex/' + name + '.png'
        task.automated = True
        task.prompt = False
        task.replace_identical = True
        task.exporter = unreal.TextureExporterPNG()
        ok = unreal.Exporter.run_asset_export_task(task)
        settings = {}
        for key in SETTINGS:
            value = tex.get_editor_property(key)
            settings[key] = value if isinstance(value, (bool, int, float)) else str(value.name)
        table[name] = {'size': list(source_size(tex)), 'settings': settings}
        log('export %s ok=%s size=%s settings=%s' % (name, ok, source_size(tex), settings))
    json.dump(table, open(RIG + '/tex/settings.json', 'w', encoding='utf-8'), indent=1)
    log('exported %d textures' % len(table))


def do_import():
    table = json.load(open(RIG + '/tex/settings.json', encoding='utf-8'))
    tasks = []
    for name in sorted(table):
        png = RIG + '/tex_small/' + name + '.png'
        if not os.path.isfile(png):
            raise RuntimeError('missing ' + png)
        task = unreal.AssetImportTask()
        task.filename = png
        task.destination_path = SRC
        task.destination_name = name
        task.replace_existing = True
        task.replace_existing_settings = False
        task.automated = True
        task.save = False
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    enums = {'compression_settings': unreal.TextureCompressionSettings, 'lod_group': unreal.TextureGroup,
             'mip_gen_settings': unreal.TextureMipGenSettings, 'filter': unreal.TextureFilter,
             'address_x': unreal.TextureAddress, 'address_y': unreal.TextureAddress}
    for name, tex in textures():
        want = table[name]['settings']
        fixed = []
        for key in SETTINGS:
            value = tex.get_editor_property(key)
            now = value if isinstance(value, (bool, int, float)) else str(value.name)
            if now != want[key]:
                tex.set_editor_property(key, getattr(enums[key], want[key]) if key in enums else want[key])
                fixed.append('%s %s->%s' % (key, now, want[key]))
        eal.save_loaded_asset(tex)
        log('import %s size %s -> %s%s' % (name, table[name]['size'], source_size(tex), (' restored: ' + ', '.join(fixed)) if fixed else ''))
    log('imported %d textures' % len(tasks))


try:
    step = os.environ.get('TANK_TEX_STEP', '')
    if step == 'export': do_export()
    elif step == 'import': do_import()
    else: raise RuntimeError('set TANK_TEX_STEP=export|import')
    log('done ok')
except Exception:
    log('FAILED\n' + traceback.format_exc())
