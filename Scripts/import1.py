import unreal, json, os, traceback
AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
RAW = 'E:/FlashlightUE5/RawAssets/'
REPORT = {}

def imp(files, dest):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', f)
        t.set_editor_property('destination_path', dest)
        t.set_editor_property('automated', True)
        t.set_editor_property('save', True)
        t.set_editor_property('replace_existing', True)
        tasks.append(t)
    AT.import_asset_tasks(tasks)
    out = []
    for t in tasks:
        out += [str(p) for p in t.get_editor_property('imported_object_paths')]
    return out

try:
    # textures
    tex = [] and sorted(RAW + 'tex/' + f for f in os.listdir(RAW + 'tex') if f.endswith('.png'))
    REPORT['tex'] = imp(tex, '/Game/Tex')
    for p in REPORT['tex']:
        t = unreal.load_asset(p)
        n = t.get_name()
        if n.endswith('_N'):
            t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
            t.set_editor_property('srgb', False)
        elif n.endswith('_R'):
            t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
            t.set_editor_property('srgb', False)
        elif n == 'T_keyart':
            t.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
            t.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            t.set_editor_property('never_stream', True)
        elif n.startswith('T_mark'):
            t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_GRAYSCALE)
        EAL.save_loaded_asset(t)
    REPORT['ies'] = []
    # audio
    wavs = [] and sorted(RAW + 'audio/' + f for f in os.listdir(RAW + 'audio') if f.endswith('.wav'))
    REPORT['audio'] = imp(wavs, '/Game/Audio')
    for p in REPORT['audio']:
        s = unreal.load_asset(p)
        if s.get_name() in ('S_ambience', 'S_light_hum', 'S_drone'):
            s.set_editor_property('looping', True)
            EAL.save_loaded_asset(s)
    # fonts
    # models
    REPORT['models'] = {}
    for name in ['desk', 'fusebox', 'shelf', 'flashlight', 'ghost']:
        REPORT['models'][name] = imp([RAW + 'models/' + name + '.fbx'], '/Game/Models/' + name.capitalize())
    # map
    if not EAL.does_asset_exist('/Game/Maps/Main'):
        AT.create_asset('Main', '/Game/Maps', unreal.World, unreal.WorldFactory())
        EAL.save_asset('/Game/Maps/Main')
except Exception:
    REPORT['error'] = traceback.format_exc()

# inventory of everything
inv = []
for p in EAL.list_assets('/Game', recursive=True):
    a = EAL.load_asset(p)
    e = {'path': p, 'class': a.get_class().get_name()}
    try:
        if isinstance(a, unreal.StaticMesh):
            b = a.get_bounding_box(); e['min'] = [b.min.x, b.min.y, b.min.z]; e['max'] = [b.max.x, b.max.y, b.max.z]
            e['tris'] = a.get_num_triangles(0) if hasattr(a, 'get_num_triangles') else None
            e['mats'] = [str(m.get_editor_property('material_interface').get_path_name()) if m.get_editor_property('material_interface') else None for m in a.get_editor_property('static_materials')]
        elif isinstance(a, unreal.SkeletalMesh):
            b = a.get_bounds(); e['origin'] = [b.origin.x, b.origin.y, b.origin.z]; e['extent'] = [b.box_extent.x, b.box_extent.y, b.box_extent.z]
            e['mats'] = [str(m.get_editor_property('material_interface').get_path_name()) if m.get_editor_property('material_interface') else None for m in a.get_editor_property('materials')]
            sk = a.get_editor_property('skeleton'); e['skeleton'] = sk.get_path_name() if sk else None
        elif isinstance(a, unreal.AnimSequence):
            e['len'] = a.get_editor_property('sequence_length') if hasattr(a, 'sequence_length') else unreal.AnimationLibrary.get_sequence_length(a)
            e['frames'] = unreal.AnimationLibrary.get_num_frames(a)
        elif isinstance(a, unreal.MaterialInstanceConstant):
            e['parent'] = a.get_editor_property('parent').get_path_name() if a.get_editor_property('parent') else None
            e['texparams'] = {str(v.parameter_info.name): (v.parameter_value.get_path_name() if v.parameter_value else None) for v in a.get_editor_property('texture_parameter_values')}
        elif isinstance(a, unreal.Texture2D):
            e['size'] = [a.blueprint_get_size_x(), a.blueprint_get_size_y()]
            e['comp'] = str(a.get_editor_property('compression_settings'))
    except Exception as ex:
        e['err'] = str(ex)
    inv.append(e)
REPORT['inventory'] = inv
open('E:/FlashlightUE5/Scripts/import1_report.json', 'w').write(json.dumps(REPORT, indent=1))
