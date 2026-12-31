"""Editor build for the mill, the real Geometry Collections, and their common materials."""
from pathlib import Path
import json,unreal as u

root=Path(u.Paths.project_dir()).resolve()
src=root/'Saved/Fieldworks'
data=json.loads((src/'yard.json').read_text())
folder='/Game/Rylra/Works/Fractures'
assert (root/'Rylra.uproject').is_file()
lib=u.EditorAssetLibrary
lib.make_directory(folder)
tools=u.AssetToolsHelpers.get_asset_tools()
sm=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
graph=u.MaterialEditingLibrary

def ingest(path,where,expected):
    if not lib.does_asset_exist(expected):
        task=u.AssetImportTask()
        task.filename=str(path)
        task.destination_path=where
        task.automated=True
        task.save=True
        tools.import_asset_tasks([task])
        assert task.imported_object_paths,path
    obj=lib.load_asset(expected)
    assert obj,expected
    return obj

def create(name):
    path=folder+'/'+name
    if lib.does_asset_exist(path): return lib.load_asset(path)
    return tools.create_asset(name,folder,u.Material,u.MaterialFactoryNew())

def node(kind,x,y,**kwargs):
    ref=graph.create_material_expression(mat,kind,x,y)
    for k,v in kwargs.items():ref.set_editor_property(k,v)
    return ref
def const(v,y):
    return node(u.MaterialExpressionConstant,-330,y,r=v)
def link(expr,key,pin=''):
    assert graph.connect_material_property(expr,pin,getattr(u.MaterialProperty,'MP_'+key))
def mul(a,pin,b,y):
    product=node(u.MaterialExpressionMultiply,-316,y)
    assert graph.connect_material_expressions(a,pin,product,'A')
    assert graph.connect_material_expressions(b,'',product,'B')
    return product
def usage(mat,flag):
    graph.set_base_material_usage(mat,getattr(u.MaterialUsage,'MATUSAGE_'+flag))
def save_material(mat):
    graph.recompile_material(mat)
    assert lib.save_loaded_asset(mat,False)

atlas=ingest(src/'T_Yard.png',folder,folder+'/T_Yard')
materials={}
for key in ['iron','slate','foot','red','lagoon','blue','zinc','enamel','signal']:
    pack='IntakeBridge' if key=='signal' else 'EngineHall'
    path=f'/Game/Rylra/Works/SM_{pack}/SM_{pack}/Materials/Salt_{key}'
    material=lib.load_asset(path)
    assert material,path
    materials['Salt_'+key]=material

def concrete_sample(ending,y,kind):
    img=lib.load_asset('/Game/Rylra/Works/SM_EngineHall/SM_EngineHall/Textures/rough_concrete_'+ending+'_2k')
    if img.get_editor_property('virtual_texture_streaming'):
        kind='VIRTUAL_'+kind
    return node(u.MaterialExpressionTextureSample,-1062,y,texture=img,
        sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+kind))

mat=create('M_Ballast')
graph.delete_all_material_expressions(mat)
link(concrete_sample('diff',-366,'COLOR'),'BASE_COLOR','RGB')
link(concrete_sample('nor_gl',34,'NORMAL'),'NORMAL','RGB')
link(const(.83,321),'ROUGHNESS')
usage(mat,'GEOMETRY_COLLECTIONS')
usage(mat,'NANITE')
save_material(mat)
materials['Salt_foot']=mat
mat=create('M_EnamelSigns')
mat.set_editor_property('two_sided',True)
graph.delete_all_material_expressions(mat)
ink=node(u.MaterialExpressionTextureSample,-1032,0,texture=atlas)
# UE's positive Y view looks toward a sign with local X running left.
# Reflect U inside each half of the repeating atlas.
uv=node(u.MaterialExpressionTextureCoordinate,-1850,0,u_tiling=-1.)
offset=node(u.MaterialExpressionConstant2Vector,-1850,210,r=.5,g=0.)
shift=node(u.MaterialExpressionAdd,-1520,0)
assert graph.connect_material_expressions(uv,'',shift,'A')
assert graph.connect_material_expressions(offset,'',shift,'B')
assert graph.connect_material_expressions(shift,'',ink,'UVs')
noise=concrete_sample('diff',434,'COLOR')
grime=node(u.MaterialExpressionLinearInterpolate,-683,251,const_a=.52,const_b=1.18)
assert graph.connect_material_expressions(noise,'R',grime,'Alpha')
link(mul(ink,'RGB',grime,30),'BASE_COLOR')
link(const(.48,320),'ROUGHNESS')
link(const(.35,400),'METALLIC')
usage(mat,'NANITE')
save_material(mat)
materials['Salt_enamels']=mat
mat=create('M_WiredGlass')
graph.delete_all_material_expressions(mat)
mat.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('two_sided',True)
mat.set_editor_property('translucency_lighting_mode',u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
tint=node(u.MaterialExpressionConstant3Vector,-334,0,constant=u.LinearColor(r=.078,g=.123,b=.132,a=1))
link(tint,'BASE_COLOR')
link(const(.23,224),'ROUGHNESS')
link(const(.54,368),'OPACITY')
usage(mat,'GEOMETRY_COLLECTIONS')
save_material(mat)
materials['Salt_pane']=mat

models={}
for key,count in data['triangles'].items():
    name='SM_'+key
    where=folder+'/Geometry'
    path=f'{where}/{name}/StaticMeshes/{name}'
    model=ingest(src/(name+'.gltf'),where,path)
    assert isinstance(model,u.StaticMesh)
    for i,slot in enumerate(model.get_editor_property('static_materials')):
        model.set_material(i,materials[str(slot.material_slot_name)])
    nanite=sm.get_nanite_settings(model)
    dense=count>=480 and key!='Window'
    if nanite.enabled!=dense:
        nanite.enabled=dense
        sm.set_nanite_settings(model,nanite,True)
    if '_Cell' not in key:
        setup=model.get_editor_property('body_setup')
        assert setup,key
        setup.set_editor_property('collision_trace_flag',u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert lib.save_loaded_asset(model,False)
    models[key]=model
    u.log('Arc field part '+key)

for key,shape in data['groups'].items():
    name='GC_'+key
    cells=[models[n] for n,_ in shape['cells']]
    rest=[u.Transform(location=u.Vector(*loc)) for _,loc in shape['cells']]
    asset=u.OutlandsWorldBuilder.make_fracture(name,cells,rest)
    assert isinstance(asset,u.GeometryCollection),name
    assert lib.save_loaded_asset(asset,False),name
    u.log('Arc Chaos collection '+key)
u.log('Arc imported mill '+str(len(models)))
