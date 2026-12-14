import unreal, json
rep = {}
m = unreal.load_asset('/Game/Materials/M_Prop')
for p in ['used_with_nanite', 'used_with_skeletal_mesh', 'used_with_static_lighting']:
    try: rep[p] = str(m.get_editor_property(p))
    except Exception as e: rep[p] = 'err %s' % e
for n in ['Desk']:
    mi = unreal.load_asset('/Game/Materials/MI_%s' % n)
    rep['mi_parent'] = str(mi.get_editor_property('parent').get_path_name())
open(unreal.Paths.project_dir() + 'Scripts/nanite_report.json', 'w').write(json.dumps(rep, indent=1))
