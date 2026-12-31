"""Unreal authoring pass for inventory sheets, transparent portrait and defocused world."""
from pathlib import Path
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
assets=u.AssetToolsHelpers.get_asset_tools()
lib=u.EditorAssetLibrary
g=u.MaterialEditingLibrary
dest='/Game/Rylra/FieldUI'
source=root/'Tools/Rylra/Inventory'
assert (root/'Rylra.uproject').is_file()
lib.make_directory(dest)

for name in ['T_Resources','T_Workshop','T_Gear','T_Construction','T_MeadowApproach']:
    path=dest+'/'+name
    if not lib.does_asset_exist(path):
        task=u.AssetImportTask()
        task.filename=str(source/(name+'.png'))
        task.destination_path=dest
        task.automated=True
        task.save=True
        assets.import_asset_tasks([task])
        assert task.imported_object_paths,name
    atlas=lib.load_asset(path)
    compression = u.TextureCompressionSettings.TC_BC7 if name == 'T_MeadowApproach' else u.TextureCompressionSettings.TC_EDITOR_ICON
    atlas.set_editor_property('compression_settings',compression)
    atlas.set_editor_property('lod_group',u.TextureGroup.TEXTUREGROUP_UI)
    atlas.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    atlas.set_editor_property('never_stream',True)
    atlas.set_editor_property('srgb',True)
    assert lib.save_loaded_asset(atlas,False)
    u.log('Arc UI atlas '+name)

def make(name,kind,factory):
    path=dest+'/'+name
    item=lib.load_asset(path) if lib.does_asset_exist(path) else assets.create_asset(name,dest,kind,factory)
    assert item,path
    return item

def program(name,domain):
    m=make(name,u.Material,u.MaterialFactoryNew())
    g.delete_all_material_expressions(m)
    m.set_editor_property('material_domain',domain)
    return m

def node(cls,x,y,**args):
    n=g.create_material_expression(m,cls,x,y)
    for k,v in args.items():n.set_editor_property(k,v)
    return n

def custom(name,code,kind,y,**inputs):
    args=[]
    for key in inputs:
        i=u.CustomInput()
        i.set_editor_property('input_name',key)
        args.append(i)
    n=node(u.MaterialExpressionCustom,-384,y,inputs=args,description=name,code=code,output_type=kind)
    for key,(v,pin) in inputs.items():
        assert g.connect_material_expressions(v,pin,n,key),(name,pin,key)
    return n

def finish(name):
    g.recompile_material(m)
    assert lib.save_loaded_asset(m,False)
    u.log('Arc UI material '+name)

f3=u.CustomMaterialOutputType.CMOT_FLOAT3
f1=u.CustomMaterialOutputType.CMOT_FLOAT1
prop=u.MaterialProperty
rt=make('RT_Operator',u.TextureRenderTarget2D,u.TextureRenderTargetFactoryNew())
rt.set_editor_property('render_target_format',u.TextureRenderTargetFormat.RTF_RGBA16F)
rt.set_editor_property('size_x',64)
rt.set_editor_property('size_y',96)
rt.set_editor_property('clear_color',u.LinearColor(r=0,g=0,b=0,a=1))
assert lib.save_loaded_asset(rt,False)
m=program('M_Operator',u.MaterialDomain.MD_UI)
m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
sample=node(u.MaterialExpressionTextureSampleParameter2D,-1030,0,parameter_name='Operator',texture=rt,
            sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
rgb=custom('Equipment exposure',"""
    float3 c=max(InColor,0.)*1.75;
    return saturate(pow(saturate(c/(c+.48)),.70)*1.08);
""",f3,-100,InColor=(sample,'RGB'))
opacity=custom('Silhouette','return saturate(1.0-Inv);',f1,166,Inv=(sample,'A'))
assert g.connect_material_property(rgb,'',prop.MP_EMISSIVE_COLOR)
assert g.connect_material_property(opacity,'',prop.MP_OPACITY)
finish('portrait')
m=program('M_FieldGlass',u.MaterialDomain.MD_POST_PROCESS)
m.set_editor_property('blendable_location',u.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
img=node(u.MaterialExpressionSceneTexture,-950,0,scene_texture_id=u.SceneTextureId.PPI_POST_PROCESS_INPUT0,filtered=True)
glass=custom('Defocus',"""
    const int SourceId=PPI_PostProcessInput0;
    float2 uv=GetDefaultSceneTextureUV(Parameters,SourceId);
    float2 panel=GetViewportUV(Parameters);
    float2 px=GetSceneTextureBufferSize(SourceId).zw*GetSceneTextureViewSize(SourceId).y/900.;
    float3 rgb=Scene.rgb;
    float weight=1.;
    [unroll] for (int i=0;i<24;++i) {
        float phase=float(i)*2.399963;
        float r=sqrt((float(i)+.5)/24.);
        float2 dir=float2(cos(phase),sin(phase));
        float w=1.-.56*r;
        float2 tap=ClampSceneTextureUV(uv+px*dir*r*9.5,SourceId);
        rgb+=SceneTextureLookup(tap,SourceId,true).rgb*w;
        weight+=w;
    }
    rgb/=weight;
    float2 p=panel*2.-1.;
    float edge=1.-.19*dot(p,p);
    float grain=frac(52.982*frac(dot(Parameters.SvPosition.xy,float2(.06711056,.00583715))))-.5;
    float luma=dot(rgb,float3(.24,.66,.10));
    float3 sceneTint=lerp(luma.xxx,rgb,.49)*float3(.54,.535,.518);
    return saturate((sceneTint+float3(.04,.04,.038))*edge+.023*grain);
""",f3,0,Scene=(img,'Color'))
assert g.connect_material_property(glass,'',prop.MP_EMISSIVE_COLOR)
finish('glass')
