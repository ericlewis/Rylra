"""Build animated storm streaks and fire using the original ribbon meshes."""
from pathlib import Path
import unreal as u
dest='/Game/Rylra/Weather'
root=Path(u.Paths.project_dir()).resolve()
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
graph=u.MaterialEditingLibrary
meshes=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
# UV.x carries a distinct phase per ribbon. Advect three scales of turbulence upward
# and thin the silhouette near the rim so intersecting ribbons have no visible seam.
flame="""
    float blade=floor(Tex.x*.5);
    float x=Tex.x-blade*2.-.5;
    float y=saturate(Tex.y);
    float p=Seconds*(2.3+.16*blade)+blade*3.7;
    float2 q=float2(x*5.1+blade*13.7,y*3.5-p);
    float n=0.;
    float amp=.55;
    [unroll] for (int oct=0;oct<3;++oct) {
        float2 cell=floor(q);
        float2 f=frac(q);
        f=f*f*(3.-2.*f);
        float index=dot(cell,float2(1.,137.));
        float4 samples=frac(sin(index+float4(0.,1.,137.,138.))*43758.54);
        n+=amp*lerp(lerp(samples.x,samples.y,f.x),lerp(samples.z,samples.w,f.x),f.y);
        q=q*2.09+float2(3.4,-.18*p);
        amp*=.48;
    }
    float drift=(.062*sin(2.1*p-y*7.)+.11*sin(p-4.5*y))*y;
    float edge=abs(x+drift+(n-.47)*.32);
    float heat=saturate(1.24-y*1.19-edge*3.2+(n-.47)*1.4);
    float feather=smoothstep(0.,.045,y)*(1.-smoothstep(.65,.995,y))*(1.-smoothstep(.32,.5,abs(x)));
    heat=smoothstep(.14,.98,heat)*feather;
    float phase=frac(.86*Seconds+blade*.371);
    float2 dist=float2(x-.23*sin(2.2*phase+blade*3.5),y-phase);
    float spark=saturate(1.-length(dist*float2(111.,41.)))*feather*smoothstep(.15,.46,phase);
"""
fire_code={
    'Flame taper':flame+'return .42*heat+.7*spark;',
    'Temperature':flame+"""
        float core=smoothstep(.55,1.,heat)*(1.-smoothstep(.12,.54,y));
        return lerp(float3(.28,.018,.0005),float3(1.,.19,.012),core)+spark*float3(2.,.48,.03);
    """
}
def node(cls,x,y,**props):
    n=graph.create_material_expression(m,cls,x,y)
    for k,v in props.items():n.set_editor_property(k,v)
    return n
def shader(label,code,out,y,inputs):
    names=[]
    for key in inputs:
        e=u.CustomInput()
        e.set_editor_property('input_name',key)
        names.append(e)
    n=node(u.MaterialExpressionCustom,-320,y,description=label,code=code,inputs=names,output_type=out)
    for key,src in inputs.items():
        assert graph.connect_material_expressions(src,'',n,key)
    return n
def attach(n,target):
    assert graph.connect_material_property(n,'',target)
for kind in ['Drizzle','Embers']:
    path=dest+'/SM_'+kind
    if not lib.does_directory_exist(path):
        task=u.AssetImportTask()
        task.filename=str(root/'Saved/Weather'/('SM_'+kind+'.gltf'))
        task.destination_path=dest
        task.automated=True
        task.save=True
        tools.import_asset_tasks([task])
    mesh=next(lib.load_asset(p) for p in lib.list_assets(dest,True,False) if '/StaticMeshes/' in p and p.endswith('SM_'+kind))
    settings=meshes.get_nanite_settings(mesh)
    if settings.enabled:
        settings.enabled=False
        meshes.set_nanite_settings(mesh,settings,True)
    mat_path=dest+'/M_'+kind
    if lib.does_asset_exist(mat_path):
        # 5.9 keeps loaded material expressions rooted. Change only the authored
        # code nodes and leave all live graph connections intact.
        m=lib.load_asset(mat_path)
        if kind=='Embers':
            changed=set()
            for e in graph.get_material_expressions(m):
                if isinstance(e,u.MaterialExpressionCustom):
                    label=e.get_editor_property('description')
                    e.set_editor_property('code',fire_code[label])
                    changed.add(label)
            assert changed==set(fire_code)
            graph.recompile_material(m)
            assert lib.save_loaded_asset(m,False)
        u.log('Rylra weather verified '+mesh.get_path_name())
        continue
    else:
        m=tools.create_asset('M_'+kind,dest,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT if kind=='Drizzle' else u.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided',True)
    uv=node(u.MaterialExpressionTextureCoordinate,-1020,50)
    time=node(u.MaterialExpressionTime,-1020,260)
    inputs={'Tex':uv,'Seconds':time}
    if kind=='Drizzle':
        density=node(u.MaterialExpressionScalarParameter,-1020,520,parameter_name='Squall',default_value=1.)
        inputs['Rain']=density
        off=shader('Drop flight',"""
            float speed=0.75+0.25*frac(Tex.x*371.97);
            float fall=(Tex.x-frac(Tex.x-Seconds*speed))*1100;
            return float3(fall*.17,fall*.075,-fall);
        """,u.CustomMaterialOutputType.CMOT_FLOAT3,440,inputs)
        alpha=shader('Drop exposure',"""
            float trail=saturate(1.0-abs(Tex.y-.52)*2.);
            float visible=smoothstep(0.,.14,Rain-frac(Tex.x*231.2));
            return .19*visible*trail;
        """,u.CustomMaterialOutputType.CMOT_FLOAT1,190,inputs)
        color=node(u.MaterialExpressionConstant3Vector,-300,-90,constant=u.LinearColor(.29,.36,.41,1))
        attach(off,u.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    else:
        alpha=shader('Flame taper',fire_code['Flame taper'],u.CustomMaterialOutputType.CMOT_FLOAT1,180,inputs)
        color=shader('Temperature',fire_code['Temperature'],u.CustomMaterialOutputType.CMOT_FLOAT3,-80,inputs)
    attach(alpha,u.MaterialProperty.MP_OPACITY)
    attach(color,u.MaterialProperty.MP_EMISSIVE_COLOR)
    graph.recompile_material(m)
    assert lib.save_loaded_asset(m,False)
    mesh.set_material(0,m)
    assert lib.save_loaded_asset(mesh,False)
    u.log('Rylra weather geometry '+mesh.get_path_name())
