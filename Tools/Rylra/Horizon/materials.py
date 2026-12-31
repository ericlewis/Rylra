"""Compile Horizon surfaces. All emitters use the live station clock and weather."""
import unreal as u
import json
from pathlib import Path

root=Path(u.Paths.project_dir()).resolve()
assert (root/'Rylra.uproject').exists()
out=root/'Saved/Horizon'
catalog=json.loads((out/'kit.json').read_text())
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
graph=u.MaterialEditingLibrary
sm=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
folder='/Game/Rylra/Horizon/Materials'
collection=lib.load_asset('/Game/Outlands/Presentation/Atmosphere/MPC_OutlandsWeather')
assert collection
atlas=lib.load_asset('/Game/Rylra/Horizon/Textures/T_Horizon')
atlas.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_SHARPEN4)
atlas.set_editor_property('lod_bias',-1)
atlas.set_editor_property('never_stream',True)
assert lib.save_loaded_asset(atlas,False)
metal='/Game/CitySampleBuildings/Textures/'
space='/Game/UltraDynamicSky/Textures/'
f3=u.CustomMaterialOutputType.CMOT_FLOAT3
f2=u.CustomMaterialOutputType.CMOT_FLOAT2
f1=u.CustomMaterialOutputType.CMOT_FLOAT1
prop=u.MaterialProperty
# Linear reflectance, metallic, roughness. Ceramic and painted faces have a worn clear finish.
surfaces={
    'carbon':((.035,.064,.092),.73,.36),
    'alloy':((.16,.205,.246),.78,.31),
    'gasket':((.011,.019,.024),.18,.61),
    'ceramic':((.82,.83,.68),.24,.31),
    'shell':((.52,.60,.62),.26,.41),
    'lens':((.01,.073,.118),.65,.1),
    'copper':((.96,.187,.032),.46,.36),
    'edge':((.295,.37,.44),.87,.19),
    'tool':((.044,.073,.104),.71,.30),
    'glass':((.042,.109,.165),.48,.14),
}
lights={'arc':(.014,.78,1.25),'fire':(2.3,.31,.02),'ice':(1.08,1.55,1.76),'warning':(3.7,.046,.008)}
keys=set(s[5:] for data in catalog.values() for s in data['slots'])
keys.update(surfaces)
keys.update(lights)

def source(cls,x,y,**kwargs):
    node=graph.create_material_expression(material,cls,x,y)
    for k,v in kwargs.items():node.set_editor_property(k,v)
    return node
def link(n,p,pin=''):
    assert graph.connect_material_property(n,pin,p),(name,pin,p)
def shader(label,code,kind,y,**args):
    # Updating the named nodes retains graph pins and editor layouts across balancing passes.
    if label in programs:
        n=programs[label]
        if n.get_editor_property('code')!=code:
            n.set_editor_property('code',code)
        return n
    pins=[]
    for key in args:
        it=u.CustomInput()
        it.set_editor_property('input_name',key)
        pins.append(it)
    n=source(u.MaterialExpressionCustom,-440,y,description=label,code=code,inputs=pins,output_type=kind)
    for key,src in args.items():
        obj,pin=src if isinstance(src,tuple) else (src,'')
        assert graph.connect_material_expressions(obj,pin,n,key),(label,key)
    return n
def input_node(cls,x,y,**kwargs):
    if editing:return None
    return source(cls,x,y,**kwargs)
def param(key,y):
    return input_node(u.MaterialExpressionCollectionParameter,-1280,y,collection=collection,parameter_name=key)
def tex(asset,y,kind='COLOR',coords=None):
    img=lib.load_asset(asset)
    assert img,asset
    if img.get_editor_property('virtual_texture_streaming'):
        kind='VIRTUAL_'+kind
    enum=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+kind)
    if editing:
        node=next(e for e in graph.get_material_expressions(material)
                  if isinstance(e,u.MaterialExpressionTextureSample) and e.get_editor_property('texture')==img)
        if node.get_editor_property('sampler_type')!=enum:
            node.set_editor_property('sampler_type',enum)
        return node
    t=source(u.MaterialExpressionTextureSample,-1080,y,texture=img,sampler_type=enum)
    if coords:assert graph.connect_material_expressions(coords,'',t,'UVs')
    return t
def vec(values):return 'float3('+','.join(str(x) for x in values)+')'

def surface(key):
    tint,metallic,roughness=surfaces[key]
    family='MetalBrushed' if key in ('edge','alloy','carbon','tool','lens','glass') else 'PaintedMetal'
    src=metal+family+'/T_'+family
    albedo=tex(src+'_C',-675)
    micro=tex(src+'_AORMD',-211,'LINEAR_COLOR')
    normal=tex(src+'_N',195,'NORMAL')
    rain=param('SurfaceWetness',650)
    shade=shader('Salt air',f"""
        float worn=saturate((1.-AO)*.87+(1.-Rough)*.19);
        float3 paint={vec(tint)}*(.62+.84*dot(Tex,float3(.30,.56,.14)));
        return lerp(paint,float3(.22,.25,.28),worn*worn)*lerp(1.,.70,Wet);
    """,f3,-701,Tex=(albedo,'RGB'),AO=(micro,'R'),Rough=(micro,'G'),Wet=rain)
    metal_node=shader('Substrate',f'return saturate({metallic}+(.47-AO)*.12);',f1,-475,AO=(micro,'R'))
    gloss=shader('Rain film',f'return clamp(({roughness}+.23*(Rough-.5))*(1.-.49*Wet),.062,.87);',f1,-251,Rough=(micro,'G'),Wet=rain)
    bump=shader('Brushed tangent',f'return normalize(float3(N.xy*{.34 if family=="PaintedMetal" else .52},1.));',f3,180,N=(normal,'RGB'))
    for n,p in [(shade,prop.MP_BASE_COLOR),(metal_node,prop.MP_METALLIC),(gloss,prop.MP_ROUGHNESS),(bump,prop.MP_NORMAL)]:link(n,p)
    if not editing:link(micro,prop.MP_AMBIENT_OCCLUSION,'R')
    if key=='glass':
        window=shader('Inhabited floors',"""
            float2 p=float2((Point.x+Point.y)/157.,Point.z/251.);
            float2 cell=floor(p);
            float k=frac(sin(dot(cell,float2(17.14,61.37)))*423.15);
            float2 uv=frac(p);
            float lit=step(.052,min(uv.x,uv.y))*step(max(uv.x,uv.y),.96);
            float blinds=lerp(.65,1.,step(.15,frac(uv.y*9.)));
            float3 hue=lerp(float3(.12,.65,1.1),float3(1.,.41,.089),step(.81,k));
            return (.016+.51*Dark)*lit*blinds*step(.49,k)*hue;
        """,f3,433,Point=input_node(u.MaterialExpressionWorldPosition,-1350,937),Dark=param('NightAlpha',783))
        link(window,prop.MP_EMISSIVE_COLOR)

def emissive(key):
    clock=input_node(u.MaterialExpressionTime,-1400,-430)
    dark=param('NightAlpha',-290)
    if key in lights:
        pulse={'warning':'(.19+.81*smoothstep(.74,1.,sin(2.8*TimeS+dot(Point.xy,float2(.0008,.0006)))))',
               'arc':'(.89+.4*pow(saturate(.5+.5*cos(Point.x*.006+Point.y*.002-TimeS*2.7)),12.))'}.get(key,'1.')
        res=shader('Grid voltage',f"""
            float gain=(1.-.75*Dark)*lerp(1.,.8,Cloud);
            return {vec(lights[key])}*gain*{pulse};
        """,f3,-330,TimeS=clock,Dark=dark,Cloud=param('Squall',-120),Point=input_node(u.MaterialExpressionWorldPosition,-1300,40))
    elif key=='reserve':
        level=input_node(u.MaterialExpressionScalarParameter,-1120,201,parameter_name='Reserve',default_value=1.)
        res=shader('Life gauge',"""
            float segment=floor(saturate(1.-Tex.y)*9.);
            float lit=step(segment+.4,9.*Power);
            float ordinate=1.-smoothstep(.69,.85,frac((1.-Tex.y)*9.));
            float side=1.-smoothstep(.78,1.,abs(Tex.x*2.-1.));
            float3 colour=lerp(float3(2.2,.095,.008),float3(.015,1.1,1.52),smoothstep(.25,.55,Power));
            float pulse=1.-(1.-smoothstep(.16,.35,Power))*(.4+.4*sin(TimeS*8.));
            return float3(.001,.004,.006)+(.018+lit*.97)*ordinate*side*colour*(1.-.66*Dark)*pulse;
        """,f3,-228,Tex=input_node(u.MaterialExpressionTextureCoordinate,-1090,-14),
            Power=level,Dark=dark,TimeS=clock)
    elif key=='display':
        res=shader('Phosphor',"""
            float scan=.93+.07*sin(Tex.y*1952.+TimeS*2.5);
            return min(1.9,Screen*1.06)*scan*(1.-.67*Dark)+float3(.001,.004,.006);
        """,f3,21,Screen=(tex('/Game/Rylra/Horizon/Textures/T_Horizon',60),'RGB'),Tex=input_node(u.MaterialExpressionTextureCoordinate,-1280,-50),TimeS=clock,Dark=dark)
    elif key=='gas':
        res=shader('High atmosphere',"""
            float day=saturate(dot(N,normalize(float3(.22,.83,.57)))*1.32+.16);
            float limb=pow(1.-saturate(dot(N,V)),3.45);
            float bands=saturate(dot(Albedo,float3(.42,.43,.15))*1.8);
            float3 cloud=lerp(float3(.085,.19,.28),float3(.87,.66,.46),bands);
            float3 terminator=lerp(float3(.056,.102,.155),float3(.005,.008,.027),Dark);
            return terminator+cloud*(day*.76+.027)*(1.-.8*Dark)+limb*float3(.22,.55,.95)*(.72+.28*day)*(1.-.69*Dark);
        """,f3,0,N=input_node(u.MaterialExpressionPixelNormalWS,-1060,450),V=input_node(u.MaterialExpressionCameraVectorWS,-1060,615),Albedo=(tex(space+'Space/Planets_Moons/Gas_Giant_Color_1',43),'RGB'),Dark=dark)
    elif key=='rings':
        coord=input_node(u.MaterialExpressionTextureCoordinate,-1200,40)
        res=shader('Ice',"""
            return lerp(float3(.265,.49,.73),float3(.96,.705,.43),UV.x)*(1.-Dark*.87);
        """,f3,-50,Dark=dark,UV=coord)
        opacity=shader('Strata',"""
            float r=UV.x;
            float c=.29+.19*cos(57.*r)+.11*sin(191.*r)+.13*sin(691.*r);
            return saturate(c)*smoothstep(.0,.18,r)*(1.-smoothstep(.73,1.,r))*
                (1.-smoothstep(.017,.024,abs(r-.57))*.75)*(1.-smoothstep(.002,.006,abs(r-.32))*.23);
        """,f1,215,UV=coord)
        link(opacity,prop.MP_OPACITY)
    elif key=='aurora':
        coord=input_node(u.MaterialExpressionTextureCoordinate,-1790,483)
        uv=shader('Magnetic drift',"""
            return float2(frac(Tex.x*4.+.25*Tex.y+TimeS*.0016),Tex.y*.57-.0021*TimeS);
        """,f2,577,Tex=coord,TimeS=clock)
        cloud=tex(space+'Clouds/Aurora_Clouds',197,'LINEAR_COLOR',uv)
        stars=tex(space+'Sky/Tiling_Stars',-138,'COLOR',coord)
        res=shader('Ionosphere',"""
            float a=Tex.x*6.2831853;
            float wave=.428+.08*sin(4.*a+TimeS*.039)+.08*cos(7.*a-TimeS*.072)+.058*sin(16.*a);
            float d=Tex.y-wave;
            float edge=exp(-abs(d)*11.)*(.51+.49*sin(a*3.+.32));
            float glow=pow(saturate(.18+Clouds.r*.92),1.28)*edge;
            float3 tint=lerp(float3(.026,.39,.32),float3(.21,.057,.34),smoothstep(-.04,.16,d));
            return (Starfield*1.37+glow*tint)*pow(Night,1.9)*smoothstep(.05,.18,Tex.y)*(1.-smoothstep(1.,1.51,Tex.y))*(1.-.85*Storm);
        """,f3,-527,TimeS=clock,Night=dark,Tex=coord,Clouds=(cloud,'RGB'),Starfield=(stars,'RGB'),Storm=param('Squall',-950))
    else:
        raise RuntimeError(key)
    link(res,prop.MP_EMISSIVE_COLOR)

materials={}
for k in sorted(keys):
    name='M_Horizon_'+k
    path=folder+'/'+name
    editing=lib.does_asset_exist(path)
    material=lib.load_asset(path) if editing else tools.create_asset(name,folder,u.Material,u.MaterialFactoryNew())
    assert material,name
    programs={e.get_editor_property('description'):e for e in graph.get_material_expressions(material)
              if isinstance(e,u.MaterialExpressionCustom)}
    if k in surfaces:
        surface(k)
    else:
        material.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
        if k in ('aurora','rings'):
            material.set_editor_property('two_sided',True)
            material.set_editor_property('blend_mode',u.BlendMode.BLEND_ADDITIVE if k=='aurora' else u.BlendMode.BLEND_TRANSLUCENT)
        # A visible planet only covers a small angle. SkyAtmosphere owns the background.
        if k=='gas':material.set_editor_property('is_sky',False)
        emissive(k)
    if k not in ('rings','aurora','gas'):
        for usage in ['MATUSAGE_NANITE','MATUSAGE_INSTANCED_STATIC_MESHES']:
            graph.set_base_material_usage(material,getattr(u.MaterialUsage,usage))
    if k=='gasket':
        graph.set_base_material_usage(material,u.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    graph.recompile_material(material)
    assert lib.save_loaded_asset(material,False)
    materials[k]=material
    u.log('Arc material '+k)
for asset,d in catalog.items():
    m=lib.load_asset(d['path'])
    assert m,asset
    settings=sm.get_nanite_settings(m)
    nanite=asset not in ('SM_Pelagos','SM_Belts','SM_PolarSky','SM_Hatchet','SM_Borer','SM_Surveyor','SM_Inductor','SM_Lifeline','SM_VisorLink','SM_Shuttle')
    if settings.enabled!=nanite:
        settings.enabled=nanite
        sm.set_nanite_settings(m,settings,True)
    for i,slot in enumerate(d['slots']):
        m.set_material(i,materials[slot[5:]])
    assert lib.save_loaded_asset(m,False)
    u.log('Arc surfaced '+asset)
u.log('Arc materials complete')
