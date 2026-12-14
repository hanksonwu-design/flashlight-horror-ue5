import unreal, json
rep = {}
mel = unreal.MaterialEditingLibrary
m = unreal.load_asset('/Game/Materials/M_Prop')
rep['set_usage'] = str(mel.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_NANITE))
mel.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)
for n in ['Desk', 'Fusebox', 'Shelf', 'Flashlight']:
    mi = unreal.load_asset('/Game/Materials/MI_%s' % n)
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    mesh = unreal.load_asset('/Game/Models/%s/%s' % (n, n.lower()))
    try:
        ns = mesh.get_editor_property('nanite_settings')
        rep[n] = 'nanite=%s' % ns.get_editor_property('enabled')
    except Exception as e:
        rep[n] = 'err %s' % e
open(unreal.Paths.project_dir() + 'Scripts/nanite_report.json', 'w').write(json.dumps(rep, indent=1))
