"""Give asphalt and concrete a continuous, weather-dependent rain film."""
from pathlib import Path
import json
import unreal as u
root=Path(u.Paths.project_dir()).resolve()
works=json.loads((root/'Saved/Works.json').read_text())
lib=u.EditorAssetLibrary
mel=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
path='/Game/Rylra/Weather'
collection=lib.load_asset('/Game/Outlands/Presentation/Atmosphere/MPC_OutlandsWeather')
parameters=list(collection.get_editor_property('scalar_parameters'))
for key in ('Squall','SurfaceWetness'):
    if not any(str(e.get_editor_property('parameter_name'))==key for e in parameters):
        param=u.CollectionScalarParameter()
        param.set_editor_property('parameter_name',key)
        param.set_editor_property('default_value',0.)
        parameters.append(param)
collection.set_editor_property('scalar_parameters',parameters)
assert lib.save_loaded_asset(collection,False)
def make(cls,x,y,**props):
    ex=mel.create_material_expression(m,cls,x,y)
    for k,v in props.items():ex.set_editor_property(k,v)
    return ex
def custom(name,code,output,y,values):
    pins=[]
    for k in values:
        pin=u.CustomInput()
        pin.set_editor_property('input_name',k)
        pins.append(pin)
    graph=make(u.MaterialExpressionCustom,-350,y,inputs=pins,description=name,code=code,output_type=output)
    for k,(ex,channel) in values.items():assert mel.connect_material_expressions(ex,channel,graph,k)
    return graph
def plug(expr,prop,pin=''):
    assert mel.connect_material_property(expr,pin,prop)
for key,tex,base in [('Road','asphalt_02','Salt_road'),('Grit','gravel_concrete_03','Salt_grit')]:
    name='M_Wet'+key
    obj=lib.load_asset(works['SM_'+key]['path'])
    target=path+'/'+name
    shader=None
    if lib.does_asset_exist(target):
        shader=lib.load_asset(target)
    else:
        m=tools.create_asset(name,path,u.Material,u.MaterialFactoryNew())
        source=f'/Game/Rylra/Works/SM_{key}/SM_{key}/Textures/{tex}'
        def sample(suffix,kind,y):
            t=lib.load_asset(source+suffix+'_2k')
            assert t
            if kind=='MASKS':
                t.set_editor_property('srgb',False)
                t.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS)
                lib.save_loaded_asset(t)
            return make(u.MaterialExpressionTextureSample,-1200,y,texture=t,sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+kind))
        diff=sample('_diff','COLOR',-490)
        normals=sample('_nor_gl','NORMAL',120)
        arm=sample('_arm','MASKS',570)
        world=make(u.MaterialExpressionWorldPosition,-1190,-790)
        wet=make(u.MaterialExpressionCollectionParameter,-1180,-880,collection=collection,parameter_name='SurfaceWetness')
        rain=make(u.MaterialExpressionCollectionParameter,-1180,-980,collection=collection,parameter_name='Squall')
        clock=make(u.MaterialExpressionTime,-1200,-1090)
        f3=u.CustomMaterialOutputType.CMOT_FLOAT3
        f1=u.CustomMaterialOutputType.CMOT_FLOAT1
        film=custom('Water held in depressions',"""
            float2 p=Position.xy*.01;
            float grade=.26*sin(.81*p.x+sin(.6*p.y))+.22*sin(p.y*1.7+p.x*.32)+.12*cos(p.x*3.6-p.y*.98);
            float relief=grade+(1.-AO)*1.6+(1.-Rough)*.28;
            return saturate(Wet*(.42+.58*smoothstep(.1,.33,relief)));
        """,f1,-750,{'Position':(world,''),'AO':(arm,'R'),'Rough':(arm,'G'),'Wet':(wet,'')})
        color=custom('Damp aggregate','return Albedo*float3(.61,.57,.51)*(1.-.65*Film);',f3,-370,{'Albedo':(diff,'RGB'),'Film':(film,'')})
        reflect=custom('Puddle reflections','return lerp(clamp(Rough,.54,.98),.09,Film);',f1,-70,{'Rough':(arm,'G'),'Film':(film,'')})
        wave=custom('Rain rings',"""
            float2 p=Location.xy*.029;
            float2 id=floor(p);
            float seed=frac(sin(dot(id,float2(7.138,71.39)))*343.73);
            float phase=frac(Seconds*2.07+seed);
            float2 v=frac(p)-.5;
            float r=length(v);
            float ripple=sin(90.*(r-phase*.52))*(1.-smoothstep(.0,.10,abs(r-phase*.48)))*(1.-phase);
            float2 slope=N.xy*(1.-.93*Film)+v/max(.02,r)*ripple*.095*Rain*Film;
            return normalize(float3(slope,1.));
        """,f3,280,
            {'N':(normals,'RGB'),'Location':(world,''),'Seconds':(clock,''),'Rain':(rain,''),'Film':(film,'')})
        plug(color,u.MaterialProperty.MP_BASE_COLOR)
        plug(reflect,u.MaterialProperty.MP_ROUGHNESS)
        plug(wave,u.MaterialProperty.MP_NORMAL)
        plug(arm,u.MaterialProperty.MP_AMBIENT_OCCLUSION,'R')
        mel.set_base_material_usage(m,u.MaterialUsage.MATUSAGE_NANITE)
        mel.recompile_material(m)
        assert lib.save_loaded_asset(m,False)
        shader=m
    slots=[str(e.get_editor_property('material_slot_name')) for e in obj.get_editor_property('static_materials')]
    assert base in slots,slots
    obj.set_material(slots.index(base),shader)
    assert lib.save_loaded_asset(obj,False)
    u.log('Rylra surface '+shader.get_path_name())
