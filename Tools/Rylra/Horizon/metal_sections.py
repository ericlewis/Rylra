"""Pre-fracture the mill's corrugated skins along seams and construction joints.

Generate the profiles with regular Python. In Unreal, assemble the geometry
collections from them and bind the collections to the placed mill sections.
"""
from pathlib import Path
import json
import sys

root=Path(__file__).resolve().parents[3]
out=root/'Saved/Fieldworks'
manifest=out/'sections.json'
base='/Game/Rylra/Works/Fractures'

def draw():
    sys.path.insert(0,str(Path(__file__).parent))
    from geometry import Kit, Mesh, PALETTE
    out.mkdir(parents=True,exist_ok=True)
    for slot in ('iron','slate'): PALETTE[slot]=(None,PALETTE[slot][1],PALETTE[slot][2])
    PALETTE['Galvanized']=(None,(.18,.17,.14),165)
    PALETTE['Painted']=(None,(.105,.18,.09),164)
    PALETTE['Oxide']=(None,(.08,.064,.051),140)
    geometry={}
    cuts={}
    def save(m,name):
        Mesh.export(m,'SM_'+name,out)
        geometry[name]=sum(len(p[3])//3 for p in m.parts.values())
    for whole,h,material in [('Wainscot',291.,'Painted'),('Cladding',214.,'Galvanized'),('Infill',292.,'Galvanized')]:
        # Four ribbed sheets across a bay, torn at staggered heights.
        parts=[]
        for column in range(4):
            seam=[.05,.18,-.13,.09][column]*h
            bottom=-h/2
            for row,top in enumerate([seam,h/2]):
                width=65.
                height=top-bottom-.7
                m=Kit()
                m.box(0,0,0,width,3,height,material)
                for i in range(4):
                    x=(i-1.5)*16.375
                    m.box(x,-2.35,0,4.1,3.6,height,material)
                m.box(0,0,(height/2-3)*(1 if row else -1),width,8,5,'Oxide')
                key=f'{whole}_Sheet{column}{row}'
                save(m,key)
                parts.append([key,[(column-1.5)*65.5,0,(top+bottom)*.5]])
                bottom=top
        cuts[whole]=parts
    roof=Kit()
    roof.box(0,0,0,65,296,8,'Galvanized')
    for n in range(4):roof.box((n-1.5)*16.25,0,4,4,296,5,'Oxide')
    save(roof,'EavePanel')
    cuts['RoofBay']=[['EavePanel',[(j-1.5)*66.5,i*149,3]] for j in range(4) for i in [-1,1]]
    flue=Kit()
    flue.cylinder((0,0,-84),(0,0,84),71,'Oxide',36,caps=False)
    for z in [-77,71]:
        flue.cylinder((0,0,z),(0,0,z+9),77,'Painted',36,caps=False)
    flue.cylinder((0,0,84),(0,0,-84),67,'Oxide',36,caps=False)
    flue.hoop((0,0,-81),69,4,5,'Oxide',axes=((1,0,0),(0,1,0)),n=36)
    flue.hoop((0,0,81),69,4,5,'Oxide',axes=((1,0,0),(0,1,0)),n=36)
    save(flue,'FlueRing')
    cuts['Stack']=[['FlueRing',[0,0,z]] for z in (85,257,429,601)]
    pipe=Kit()
    pipe.pipe((-123,0,0),(123,0,0),26,'Painted',1)
    # Flanges and bolts take the same rigid transform as their segment.
    save(pipe,'ReturnPipe')
    cuts['Circulation']=[['ReturnPipe',[x,0,z]] for x in (-128,128) for z in (85,181,252)]
    manifest.write_text(json.dumps(dict(profiles=geometry,cuts=cuts),indent=2))
    print(len(geometry),'profiles',sum(geometry.values()),'triangles')

def assemble(u):
    data=json.loads(manifest.read_text())
    lib=u.EditorAssetLibrary
    tools=u.AssetToolsHelpers.get_asset_tools()
    edit=u.MaterialEditingLibrary
    shared='/Game/Rylra/Works/SM_EngineHall/SM_EngineHall/Textures/'
    mats={}
    for name,tex in [('Painted','green_metal_rust'),('Galvanized','worn_corrugated_iron'),('Oxide','rust_coarse_01')]:
        dest=base+'/M_Split'+name
        if not lib.does_asset_exist(dest):
            mat=tools.create_asset('M_Split'+name,base,u.Material,u.MaterialFactoryNew())
            for suffix,sampler,key,pin,y in [('diff','COLOR','BASE_COLOR','RGB',-330),
                ('nor_gl','NORMAL','NORMAL','RGB',170),('arm','LINEAR_COLOR','ROUGHNESS','G',540)]:
                img=lib.load_asset(shared+tex+'_'+suffix+'_2k')
                if img.get_editor_property('srgb'):sampler='COLOR'
                elif 'TC_MASKS' in str(img.get_editor_property('compression_settings')):sampler='MASKS'
                if img.get_editor_property('virtual_texture_streaming'):sampler='VIRTUAL_'+sampler
                node=edit.create_material_expression(mat,u.MaterialExpressionTextureSample,-550,y)
                node.set_editor_property('texture',img)
                node.set_editor_property('sampler_type',getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+sampler))
                assert edit.connect_material_property(node,pin,getattr(u.MaterialProperty,'MP_'+key))
                if suffix=='arm':
                    assert edit.connect_material_property(node,'B',u.MaterialProperty.MP_METALLIC)
                    assert edit.connect_material_property(node,'R',u.MaterialProperty.MP_AMBIENT_OCCLUSION)
            edit.set_base_material_usage(mat,u.MaterialUsage.MATUSAGE_GEOMETRY_COLLECTIONS)
            edit.recompile_material(mat)
            assert lib.save_loaded_asset(mat,False)
        mats['Salt_'+name]=lib.load_asset(dest)
    parts={}
    for key in data['profiles']:
        name='SM_'+key
        dest=base+'/Segments'
        path=f'{dest}/{name}/StaticMeshes/{name}'
        if not lib.does_asset_exist(path):
            task=u.AssetImportTask()
            task.filename=str(out/(name+'.gltf'))
            task.destination_path=dest
            task.automated=True
            task.save=True
            tools.import_asset_tasks([task])
            assert task.imported_object_paths,name
        m=lib.load_asset(path)
        for i,t in enumerate(m.get_editor_property('static_materials')):
            k=str(t.get_editor_property('material_slot_name'))
            mat=mats.get(k)
            if mat is None:
                assert k in ('Salt_slate','Salt_iron'),k
                mat=mats['Salt_Oxide']
            m.set_material(i,mat)
        assert lib.save_loaded_asset(m,False)
        parts[key]=m
    groups={}
    for key,cells in data['cuts'].items():
        name='GC_'+key
        shapes=[parts[n] for n,_ in cells]
        transforms=[u.Transform(location=u.Vector(*pos)) for _,pos in cells]
        asset=u.OutlandsWorldBuilder.make_fracture(name,shapes,transforms)
        assert asset,name
        assert lib.save_loaded_asset(asset,False)
        groups['SM_'+key]=asset
    level='/Game/Rylra/Maps/L_MeadowReach'
    le=u.get_editor_subsystem(u.LevelEditorSubsystem)
    ed=u.get_editor_subsystem(u.EditorActorSubsystem)
    assert le.load_level(level)
    affected=[]
    for actor in ed.get_all_level_actors():
        if not isinstance(actor,u.RylraBreakable) or actor.get_path_name().split('.')[0]!=level:continue
        mesh=actor.get_component_by_class(u.StaticMeshComponent).static_mesh
        if mesh.get_name() in groups:
            actor.set_editor_property('fracture',groups[mesh.get_name()])
            affected.append(str(actor.get_editor_property('piece_id')))
    assert len(set(affected))==len(affected)>50,len(affected)
    assert le.save_current_level()
    state=json.loads((out/'scene.json').read_text())
    state['fracture_collections']=sum(1 for a in ed.get_all_level_actors() if isinstance(a,u.RylraBreakable) and a.get_editor_property('fracture'))
    (out/'scene.json').write_text(json.dumps(state,indent=2))
    u.log('Arc sheet assemblies '+str(len(affected))+' sections, '+str(state['fracture_collections'])+' total Chaos sections')

if __name__=='__main__':
    if 'unreal' in sys.modules:
        import unreal as u
        assemble(u)
    else:draw()
