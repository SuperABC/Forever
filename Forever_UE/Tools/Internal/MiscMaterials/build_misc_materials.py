# 生成两个只在一处用到的小材质(原来共用 Common/Material 下的通用材质，2026-12-16 拆到用处)：
#   /Game/Asset/Core/Characters/Avatar/M_Avatar  市民头像方块(ForeverCharacter)：贴图参数 Texture 连底色，粗糙度 0.8
#   /Game/Asset/Core/Terrain/Plain/M_Plain      平原贴图的世界坐标三向投影(火车轨道 TrackBridge 的地面槽用)
# 用法(编辑器关着)：UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -nosplash
# 可以重复跑：已存在的材质会清空节点重建。
import unreal
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
ATL = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty

def new_material(folder, name):
    path = folder + '/' + name
    if EAL.does_asset_exist(path):
        m = EAL.load_asset(path)
        MEL.delete_all_material_expressions(m)
        return m
    return ATL.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())

def node(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e

def link(a, out, b, inp):
    assert MEL.connect_material_expressions(a, out, b, inp), (a, out, b, inp)

def finish(m, path):
    m.set_editor_property('used_with_nanite', True)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    MEL.recompile_material(m)
    EAL.save_asset(path)

# ---- 头像：一张贴图出颜色，固定粗糙度。参数名 Texture(ForeverCharacter 和渐隐模板都按这个名字)。
# M_Avatar 被 ForeverCharacter 的默认对象引用(ConstructorHelpers)，编辑器进程里是常驻对象，清空节点会断言崩溃，
# 所以已经存在就跳过；真要改就先在内容浏览器里删掉它、重启编辑器前跑本脚本。
AV = '/Game/Asset/Core/Characters/Avatar'
if unreal.EditorAssetLibrary.does_asset_exist(AV + '/M_Avatar'):
    unreal.log_warning('MISC_MATERIALS M_Avatar exists, skipped')
else:
  m = new_material(AV, 'M_Avatar')
  tex = node(m, unreal.MaterialExpressionTextureSampleParameter2D, -400, 0, parameter_name='Texture',
             texture=EAL.load_asset(AV + '/default'))
  rough = node(m, unreal.MaterialExpressionConstant, -200, 200, r=0.8)
  MEL.connect_material_property(tex, 'RGB', P.MP_BASE_COLOR)
  MEL.connect_material_property(rough, '', P.MP_ROUGHNESS)
  finish(m, AV + '/M_Avatar')
  unreal.log_warning('MISC_MATERIALS M_Avatar ok')

# ---- 平原：世界坐标三向投影(按法线主轴硬切换)，贴图固定，不再走参数。TileSize=400(原 BasicCoordinate 默认)。
PL = '/Game/Asset/Core/Terrain/Plain'
m = new_material(PL, 'M_Plain')
wp = node(m, unreal.MaterialExpressionWorldPosition, -1600, 0)
tile = node(m, unreal.MaterialExpressionConstant, -1600, 150, r=400.0)
nrm = node(m, unreal.MaterialExpressionVertexNormalWS, -1600, 300)

def uv(mask, y):
    cm = node(m, unreal.MaterialExpressionComponentMask, -1400, y, r=mask[0], g=mask[1], b=mask[2], a=False)
    link(wp, '', cm, '')
    d = node(m, unreal.MaterialExpressionDivide, -1250, y)
    link(cm, '', d, 'A'); link(tile, '', d, 'B')
    return d

uv_xy, uv_xz, uv_yz = uv((True, True, False), -200), uv((True, False, True), 0), uv((False, True, True), 200)

def axis_weight(mask, y):
    cm = node(m, unreal.MaterialExpressionComponentMask, -1400, y, r=mask[0], g=mask[1], b=mask[2], a=False)
    link(nrm, '', cm, '')
    ab = node(m, unreal.MaterialExpressionAbs, -1250, y); link(cm, '', ab, '')
    ad = node(m, unreal.MaterialExpressionAdd, -1100, y, const_b=0.5); link(ab, '', ad, 'A')
    fl = node(m, unreal.MaterialExpressionFloor, -950, y); link(ad, '', fl, '')
    return fl

wx = axis_weight((True, False, False), 400)
wz = axis_weight((False, False, True), 550)

def sampler_for(texture):
    c = texture.get_editor_property('compression_settings')
    srgb = texture.get_editor_property('srgb')
    T = unreal.TextureCompressionSettings
    S = unreal.MaterialSamplerType
    if c == T.TC_NORMALMAP: return S.SAMPLERTYPE_NORMAL
    if c in (T.TC_GRAYSCALE, T.TC_ALPHA): return S.SAMPLERTYPE_GRAYSCALE if srgb else S.SAMPLERTYPE_LINEAR_GRAYSCALE
    if c == T.TC_MASKS: return S.SAMPLERTYPE_MASKS
    return S.SAMPLERTYPE_COLOR if srgb else S.SAMPLERTYPE_LINEAR_COLOR

def triplanar(texture, sampler, y):
    sampler = sampler_for(texture)
    unreal.log_warning('MISC_MATERIALS sampler %s %s' % (texture.get_name(), sampler))
    s = []
    for i, u in enumerate([uv_xz, uv_yz, uv_xy]):
        t = node(m, unreal.MaterialExpressionTextureSample, -800, y + i * 220, texture=texture, sampler_type=sampler)
        link(u, '', t, 'UVs')
        s.append(t)
    l0 = node(m, unreal.MaterialExpressionLinearInterpolate, -500, y)
    link(s[0], 'RGB', l0, 'A'); link(s[1], 'RGB', l0, 'B'); link(wx, '', l0, 'Alpha')
    l1 = node(m, unreal.MaterialExpressionLinearInterpolate, -300, y)
    link(l0, '', l1, 'A'); link(s[2], 'RGB', l1, 'B'); link(wz, '', l1, 'Alpha')
    return l1

col = triplanar(EAL.load_asset(PL + '/PlainDiffuse'), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -1200)
nor = triplanar(EAL.load_asset(PL + '/PlainNormal'), unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -400)
rgh = triplanar(EAL.load_asset(PL + '/PlainRoughness'), unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, 400)
# PlainRoughness 其实是 Megascans 的 ORM 打包图：R=遮蔽，G=粗糙度(B=金属度，泥土为0，不接)
rr = node(m, unreal.MaterialExpressionComponentMask, -100, 400, r=False, g=True, b=False, a=False)
link(rgh, '', rr, '')
ao = node(m, unreal.MaterialExpressionComponentMask, -100, 550, r=True, g=False, b=False, a=False)
link(rgh, '', ao, '')
MEL.connect_material_property(col, '', P.MP_BASE_COLOR)
MEL.connect_material_property(nor, '', P.MP_NORMAL)
MEL.connect_material_property(rr, '', P.MP_ROUGHNESS)
MEL.connect_material_property(ao, '', P.MP_AMBIENT_OCCLUSION)
finish(m, PL + '/M_Plain')
unreal.log_warning('MISC_MATERIALS M_Plain ok')

unreal.log_warning('MISC_MATERIALS done')
