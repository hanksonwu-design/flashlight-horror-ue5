import unreal, json, traceback
AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
R = {'log': []}
def log(*a): R['log'].append(' '.join(str(x) for x in a))
MP = unreal.MaterialProperty

def fresh(name, path, cls, factory):
    full = f'{path}/{name}'
    if EAL.does_asset_exist(full):
        EAL.delete_asset(full)
    return AT.create_asset(name, path, cls, factory)

def N(mat, cls, x=0, y=0, **props):
    e = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e
def C(a, ao, b, bi):
    ok = MEL.connect_material_expressions(a, ao, b, bi)
    if not ok: log('CONNECT FAIL', a.get_name(), ao, '->', b.get_name(), bi)
def P(a, ao, prop):
    ok = MEL.connect_material_property(a, ao, prop)
    if not ok: log('PROP FAIL', a.get_name(), ao, prop)
def tparam(mat, name, tex, stype, x, y):
    return N(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, texture=unreal.load_asset(tex), sampler_type=stype)
def sparam(mat, name, v, x, y):
    return N(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)
def vparam(mat, name, c, x, y):
    return N(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*c))
def mul(mat, a, ao, b, bo, x=0, y=0):
    m = N(mat, unreal.MaterialExpressionMultiply, x, y); C(a, ao, m, 'A'); C(b, bo, m, 'B'); return m
def finish(mat):
    MEL.recompile_material(mat); EAL.save_loaded_asset(mat)
ST = unreal.MaterialSamplerType
TCS = unreal.TextureCompressionSettings

try:
    # linear data textures from Tripo
    for m in ['Desk', 'Fusebox', 'Shelf', 'Flashlight', 'Ghost']:
        for k in ['roughness', 'metallic']:
            t = unreal.load_asset(f'/Game/Models/{m}/{m.lower()}_{k}')
            t.set_editor_property('srgb', False); t.set_editor_property('compression_settings', TCS.TC_MASKS)
            EAL.save_loaded_asset(t)

    # ---------- M_World : world-aligned PBR for boxes (walls, floors, trims)
    mat = fresh('M_World', '/Game/Materials', unreal.Material, unreal.MaterialFactoryNew())
    wp = N(mat, unreal.MaterialExpressionWorldPosition, -1600, 0)
    nrm = N(mat, unreal.MaterialExpressionVertexNormalWS, -1600, 300)
    absn = N(mat, unreal.MaterialExpressionAbs, -1450, 300); C(nrm, '', absn, '')
    nz = N(mat, unreal.MaterialExpressionComponentMask, -1300, 250, r=False, g=False, b=True, a=False); C(absn, '', nz, '')
    nx = N(mat, unreal.MaterialExpressionComponentMask, -1300, 350, r=True, g=False, b=False, a=False); C(absn, '', nx, '')
    ny = N(mat, unreal.MaterialExpressionComponentMask, -1300, 450, r=False, g=True, b=False, a=False); C(absn, '', ny, '')
    half = N(mat, unreal.MaterialExpressionConstant, -1300, 550, r=0.5)
    hund = N(mat, unreal.MaterialExpressionConstant, -1300, 600, r=100.0)
    sz = N(mat, unreal.MaterialExpressionSubtract, -1150, 250); C(nz, '', sz, 'A'); C(half, '', sz, 'B')
    az = N(mat, unreal.MaterialExpressionSaturate, -900, 250); C(mul(mat, sz, '', hund, '', -1000, 250), '', az, '')
    sx = N(mat, unreal.MaterialExpressionSubtract, -1150, 400); C(nx, '', sx, 'A'); C(ny, '', sx, 'B')
    ax = N(mat, unreal.MaterialExpressionSaturate, -900, 400); C(mul(mat, sx, '', hund, '', -1000, 400), '', ax, '')
    wxy = N(mat, unreal.MaterialExpressionComponentMask, -1400, -200, r=True, g=True, b=False, a=False); C(wp, '', wxy, '')
    wxz = N(mat, unreal.MaterialExpressionComponentMask, -1400, -100, r=True, g=False, b=True, a=False); C(wp, '', wxz, '')
    wyz = N(mat, unreal.MaterialExpressionComponentMask, -1400, 0, r=False, g=True, b=True, a=False); C(wp, '', wyz, '')
    flip = N(mat, unreal.MaterialExpressionConstant2Vector, -1400, 100, r=1.0, g=-1.0)
    wxz2 = mul(mat, wxz, '', flip, '', -1250, -100)
    wyz2 = mul(mat, wyz, '', flip, '', -1250, 0)
    uvw = N(mat, unreal.MaterialExpressionLinearInterpolate, -1100, -50); C(wxz2, '', uvw, 'A'); C(wyz2, '', uvw, 'B'); C(ax, '', uvw, 'Alpha')
    uv = N(mat, unreal.MaterialExpressionLinearInterpolate, -950, -100); C(uvw, '', uv, 'A'); C(wxy, '', uv, 'B'); C(az, '', uv, 'Alpha')
    tu = sparam(mat, 'TileU', 200.0, -1100, 150); tv = sparam(mat, 'TileV', 200.0, -1100, 200)
    tile = N(mat, unreal.MaterialExpressionAppendVector, -950, 150); C(tu, '', tile, 'A'); C(tv, '', tile, 'B')
    uvt = N(mat, unreal.MaterialExpressionDivide, -800, -50); C(uv, '', uvt, 'A'); C(tile, '', uvt, 'B')
    bt = tparam(mat, 'BaseTex', '/Game/Tex/T_plaster_D', ST.SAMPLERTYPE_COLOR, -600, -300); C(uvt, '', bt, 'UVs')
    nt = tparam(mat, 'NormalTex', '/Game/Tex/T_plaster_N', ST.SAMPLERTYPE_NORMAL, -600, 0); C(uvt, '', nt, 'UVs')
    rt = tparam(mat, 'RoughTex', '/Game/Tex/T_plaster_R', ST.SAMPLERTYPE_MASKS, -600, 300); C(uvt, '', rt, 'UVs')
    tint = vparam(mat, 'Tint', (1, 1, 1, 1), -400, -400)
    P(mul(mat, bt, 'RGB', tint, '', -250, -300), '', MP.MP_BASE_COLOR)
    flat = N(mat, unreal.MaterialExpressionConstant3Vector, -400, -50, constant=unreal.LinearColor(0, 0, 1, 1))
    nstr = sparam(mat, 'NormalStr', 1.0, -400, 100)
    nl = N(mat, unreal.MaterialExpressionLinearInterpolate, -250, 0); C(flat, '', nl, 'A'); C(nt, 'RGB', nl, 'B'); C(nstr, '', nl, 'Alpha')
    P(nl, '', MP.MP_NORMAL)
    rmul = sparam(mat, 'RoughMul', 1.0, -400, 300); radd = sparam(mat, 'RoughAdd', 0.0, -400, 350)
    ra = N(mat, unreal.MaterialExpressionAdd, -150, 300); C(mul(mat, rt, 'R', rmul, '', -250, 300), '', ra, 'A'); C(radd, '', ra, 'B')
    rs = N(mat, unreal.MaterialExpressionSaturate, -50, 300); C(ra, '', rs, ''); P(rs, '', MP.MP_ROUGHNESS)
    P(sparam(mat, 'Metal', 0.0, -250, 450), '', MP.MP_METALLIC)
    finish(mat); M_WORLD = mat

    # ---------- M_Prop : UV PBR for Tripo props
    mat = fresh('M_Prop', '/Game/Materials', unreal.Material, unreal.MaterialFactoryNew())
    bt = tparam(mat, 'BaseTex', '/Game/Models/Desk/desk_basecolor', ST.SAMPLERTYPE_COLOR, -600, -300)
    nt = tparam(mat, 'NormalTex', '/Game/Models/Desk/desk_normal', ST.SAMPLERTYPE_NORMAL, -600, 0)
    rt = tparam(mat, 'RoughTex', '/Game/Models/Desk/desk_roughness', ST.SAMPLERTYPE_MASKS, -600, 300)
    mt = tparam(mat, 'MetalTex', '/Game/Models/Desk/desk_metallic', ST.SAMPLERTYPE_MASKS, -600, 600)
    tint = vparam(mat, 'Tint', (1, 1, 1, 1), -400, -400)
    P(mul(mat, bt, 'RGB', tint, '', -250, -300), '', MP.MP_BASE_COLOR)
    P(nt, 'RGB', MP.MP_NORMAL)
    rs = N(mat, unreal.MaterialExpressionSaturate, -100, 300); C(mul(mat, rt, 'R', sparam(mat, 'RoughMul', 1.0, -400, 350), '', -250, 300), '', rs, ''); P(rs, '', MP.MP_ROUGHNESS)
    P(mul(mat, mt, 'R', sparam(mat, 'MetalMul', 1.0, -400, 650), '', -250, 600), '', MP.MP_METALLIC)
    finish(mat); M_PROP = mat

    # ---------- M_Ghost : dithered fade, faint emissive, skeletal
    mat = fresh('M_Ghost', '/Game/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property('opacity_mask_clip_value', 0.0)
    mat.set_editor_property('used_with_skeletal_mesh', True)
    bt = tparam(mat, 'BaseTex', '/Game/Models/Ghost/ghost_basecolor', ST.SAMPLERTYPE_COLOR, -600, -300)
    nt = tparam(mat, 'NormalTex', '/Game/Models/Ghost/ghost_normal', ST.SAMPLERTYPE_NORMAL, -600, 0)
    rt = tparam(mat, 'RoughTex', '/Game/Models/Ghost/ghost_roughness', ST.SAMPLERTYPE_MASKS, -600, 300)
    tint = vparam(mat, 'Tint', (0.85, 0.88, 0.92, 1), -400, -400)
    base = mul(mat, bt, 'RGB', tint, '', -250, -300); P(base, '', MP.MP_BASE_COLOR)
    P(nt, 'RGB', MP.MP_NORMAL); P(rt, 'R', MP.MP_ROUGHNESS)
    em = mul(mat, base, '', sparam(mat, 'Emissive', 0.05, -400, -150), '', -150, -150)
    P(mul(mat, em, '', vparam(mat, 'GlowTint', (0.8, 0.9, 1.0, 1), -300, -100), '', -50, -150), '', MP.MP_EMISSIVE_COLOR)
    fade = sparam(mat, 'Fade', 1.0, -500, 500)
    cu = N(mat, unreal.MaterialExpressionCustom, -250, 500)
    cu.set_editor_property('code', 'float2 p = Parameters.SvPosition.xy + float2(5.588238, 5.588238) * float(View.StateFrameIndexMod8);\nfloat r = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));\nreturn Fade - r + 0.0001;')
    cu.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ci = unreal.CustomInput(); ci.set_editor_property('input_name', 'Fade')
    cu.set_editor_property('inputs', [ci])
    C(fade, '', cu, 'Fade'); P(cu, '', MP.MP_OPACITY_MASK)
    finish(mat); M_GHOST = mat

    # ---------- M_Simple : flat colour / emissive
    mat = fresh('M_Simple', '/Game/Materials', unreal.Material, unreal.MaterialFactoryNew())
    P(vparam(mat, 'Color', (0.5, 0.5, 0.5, 1), -400, -200), '', MP.MP_BASE_COLOR)
    P(sparam(mat, 'Rough', 0.6, -400, 0), '', MP.MP_ROUGHNESS)
    P(sparam(mat, 'Metal', 0.0, -400, 100), '', MP.MP_METALLIC)
    P(mul(mat, vparam(mat, 'Emissive', (0, 0, 0, 1), -500, 250), '', sparam(mat, 'EmissiveStr', 0.0, -500, 400), '', -250, 300), '', MP.MP_EMISSIVE_COLOR)
    finish(mat); M_SIMPLE = mat

    # ---------- M_Picture : UV textured
    mat = fresh('M_Picture', '/Game/Materials', unreal.Material, unreal.MaterialFactoryNew())
    bt = tparam(mat, 'BaseTex', '/Game/Tex/T_photo_D', ST.SAMPLERTYPE_COLOR, -600, -300)
    P(mul(mat, bt, 'RGB', vparam(mat, 'Tint', (1, 1, 1, 1), -400, -400), '', -250, -300), '', MP.MP_BASE_COLOR)
    P(sparam(mat, 'Rough', 0.45, -400, 0), '', MP.MP_ROUGHNESS)
    finish(mat); M_PIC = mat

    # ---------- M_Glow : luminous paint marks (additive, unlit)
    mat = fresh('M_Glow', '/Game/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    bt = tparam(mat, 'Tex', '/Game/Tex/T_mark1', ST.SAMPLERTYPE_GRAYSCALE, -600, -100)
    g = mul(mat, bt, 'R', vparam(mat, 'Color', (0.45, 1.0, 0.6, 1), -500, 100), '', -350, 0)
    P(mul(mat, g, '', sparam(mat, 'Intensity', 0.0, -400, 200), '', -200, 0), '', MP.MP_EMISSIVE_COLOR)
    finish(mat)

    # ---------- M_Glint : soft additive sparkle
    mat = fresh('M_Glint', '/Game/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    tc = N(mat, unreal.MaterialExpressionTextureCoordinate, -800, 0)
    ctr = N(mat, unreal.MaterialExpressionConstant2Vector, -800, 100, r=0.5, g=0.5)
    dist = N(mat, unreal.MaterialExpressionDistance, -650, 0); C(tc, '', dist, 'A'); C(ctr, '', dist, 'B')
    one = N(mat, unreal.MaterialExpressionConstant, -650, 150, r=1.0)
    d2 = mul(mat, dist, '', N(mat, unreal.MaterialExpressionConstant, -650, 100, r=2.0), '', -550, 0)
    inv = N(mat, unreal.MaterialExpressionSubtract, -450, 0); C(one, '', inv, 'A'); C(d2, '', inv, 'B')
    sat = N(mat, unreal.MaterialExpressionSaturate, -350, 0); C(inv, '', sat, '')
    pw = N(mat, unreal.MaterialExpressionPower, -250, 0); C(sat, '', pw, 'Base'); C(N(mat, unreal.MaterialExpressionConstant, -350, 100, r=3.0), '', pw, 'Exponent')
    g = mul(mat, pw, '', vparam(mat, 'Color', (1.0, 0.85, 0.55, 1), -400, 200), '', -150, 0)
    P(mul(mat, g, '', sparam(mat, 'Intensity', 0.0, -300, 300), '', -50, 0), '', MP.MP_EMISSIVE_COLOR)
    finish(mat)

    # ---------- instances
    def mi(name, parent, tex=None, sc=None, vec=None):
        m = fresh(name, '/Game/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(m, parent)
        for k, v in (tex or {}).items(): MEL.set_material_instance_texture_parameter_value(m, k, unreal.load_asset(v))
        for k, v in (sc or {}).items(): MEL.set_material_instance_scalar_parameter_value(m, k, v)
        for k, v in (vec or {}).items(): MEL.set_material_instance_vector_parameter_value(m, k, unreal.LinearColor(*v))
        MEL.update_material_instance(m); EAL.save_loaded_asset(m); return m
    def wtex(n): return {'BaseTex': f'/Game/Tex/T_{n}_D', 'NormalTex': f'/Game/Tex/T_{n}_N', 'RoughTex': f'/Game/Tex/T_{n}_R'}
    mi('MI_Wallpaper', M_WORLD, wtex('wallpaper'), {'TileU': 90.0, 'TileV': 67.5, 'NormalStr': 0.8})
    mi('MI_StudyPaper', M_WORLD, wtex('wallpaper'), {'TileU': 90.0, 'TileV': 67.5, 'NormalStr': 0.8}, {'Tint': (0.62, 0.5, 0.42, 1)})
    mi('MI_Wainscot', M_WORLD, wtex('plaster'), {'TileU': 160.0, 'TileV': 120.0, 'NormalStr': 0.6}, {'Tint': (0.34, 0.38, 0.30, 1)})
    mi('MI_Plaster', M_WORLD, wtex('plaster'), {'TileU': 220.0, 'TileV': 165.0}, {'Tint': (0.78, 0.74, 0.66, 1)})
    mi('MI_Ceiling', M_WORLD, wtex('plaster'), {'TileU': 260.0, 'TileV': 195.0, 'NormalStr': 0.5}, {'Tint': (0.62, 0.6, 0.56, 1)})
    mi('MI_Concrete', M_WORLD, wtex('plaster'), {'TileU': 180.0, 'TileV': 135.0, 'RoughAdd': -0.1}, {'Tint': (0.42, 0.4, 0.37, 1)})
    mi('MI_Terrazzo', M_WORLD, wtex('terrazzo'), {'TileU': 150.0, 'TileV': 112.5, 'NormalStr': 0.5})
    mi('MI_WoodFloor', M_WORLD, wtex('wood'), {'TileU': 180.0, 'TileV': 180.0})
    mi('MI_DarkWood', M_WORLD, wtex('wood'), {'TileU': 120.0, 'TileV': 120.0, 'RoughMul': 0.8}, {'Tint': (0.33, 0.24, 0.18, 1)})
    mi('MI_DoorWood', M_WORLD, wtex('wood'), {'TileU': 140.0, 'TileV': 140.0}, {'Tint': (0.62, 0.48, 0.36, 1)})
    mi('MI_Iron', M_WORLD, wtex('plaster'), {'TileU': 60.0, 'TileV': 60.0, 'Metal': 1.0, 'RoughMul': 0.6, 'RoughAdd': 0.1}, {'Tint': (0.32, 0.3, 0.28, 1)})
    mi('MI_Rug', M_PIC, {'BaseTex': '/Game/Tex/T_rug_D'}, {'Rough': 0.95})
    mi('MI_Photo', M_PIC, {'BaseTex': '/Game/Tex/T_photo_D'}, {'Rough': 0.35})
    mi('MI_Portrait', M_PIC, {'BaseTex': '/Game/Tex/T_portrait_D'}, {'Rough': 0.35}, {'Tint': (0.85, 0.8, 0.7, 1)})
    for m in ['Desk', 'Fusebox', 'Shelf', 'Flashlight']:
        lo = m.lower()
        inst = mi(f'MI_{m}', M_PROP, {'BaseTex': f'/Game/Models/{m}/{lo}_basecolor', 'NormalTex': f'/Game/Models/{m}/{lo}_normal',
                                      'RoughTex': f'/Game/Models/{m}/{lo}_roughness', 'MetalTex': f'/Game/Models/{m}/{lo}_metallic'})
        sm = unreal.load_asset(f'/Game/Models/{m}/{lo}')
        sm.set_material(0, inst); EAL.save_loaded_asset(sm)
    gi = mi('MI_Ghost', M_GHOST, {'BaseTex': '/Game/Models/Ghost/ghost_basecolor', 'NormalTex': '/Game/Models/Ghost/ghost_normal', 'RoughTex': '/Game/Models/Ghost/ghost_roughness'})
    sk = unreal.load_asset('/Game/Models/Ghost/ghost')
    mats = sk.get_editor_property('materials')
    for sm in mats: sm.set_editor_property('material_interface', gi)
    sk.set_editor_property('materials', mats); EAL.save_loaded_asset(sk)
    log('materials ok')
except Exception:
    R['error'] = traceback.format_exc()

# ---------- remove forward drift from the walk cycle (walk in place; code moves her)
try:
    AL = unreal.AnimationLibrary
    for nm in ['ghostwalk', 'ghostidle']:
        a = unreal.load_asset('/Game/Models/Ghost/' + nm)
        tracks = [str(t) for t in AL.get_animation_track_names(a)]
        hip = [t for t in tracks if t.lower() in ('hip', 'hips', 'pelvis')]
        log(nm, 'tracks', len(tracks), 'hip', hip, 'keys', AL.get_num_keys(a), 'frames', AL.get_num_frames(a))
        if not hip: continue
        hip = hip[0]; nk = AL.get_num_keys(a)
        poses = [AL.get_bone_poses_for_frame(a, [hip], f, False)[0] for f in range(nk)]
        f0 = poses[0].translation; f1 = poses[-1].translation
        d = unreal.Vector(f1.x - f0.x, f1.y - f0.y, f1.z - f0.z)
        log(nm, 'drift', d)
        pos, rot, scl = [], [], []
        for i, p in enumerate(poses):
            u = i / max(1, nk - 1)
            t = p.translation
            pos.append(unreal.Vector(t.x - d.x * u, t.y - d.y * u, t.z - d.z * u))
            rot.append(p.rotation); scl.append(p.scale3d)
        ctrl = a.get_editor_property('controller')
        ctrl.set_bone_track_keys(hip, pos, rot, scl)
        EAL.save_loaded_asset(a)
        chk = AL.get_bone_poses_for_frame(a, [hip], nk - 1, False)[0].translation
        log(nm, 'after last', chk)
except Exception:
    R['anim_error'] = traceback.format_exc()
open('E:/FlashlightUE5/Scripts/materials_report.json', 'w').write(json.dumps(R, indent=1))
