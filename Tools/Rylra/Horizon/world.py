"""Create the persistent station from the playable coast, preserving game settings and site IDs."""
from pathlib import Path
from functools import lru_cache
import array
import unreal as u

root = Path(u.Paths.project_dir()).resolve()
source = '/Game/Outlands/Maps/L_CoastalSurvival'
target = '/Game/Rylra/Maps/L_MeadowReach'
levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
V = u.Vector
heights = array.array('h', (root/'Saved/Horizon/MeadowHeight.i16').read_bytes())
assert len(heights)==2017**2
def height(x,y):
    return heights[(round(y/100)+1244)*2017+round(x/100)+1000]-270

@lru_cache(None)
def load(key):
    mesh=u.load_asset('/Game/MWMeadowForest/Meshes/'+key)
    assert mesh, key
    return mesh

# Convert the authored tool nodes to local species. The tool collision represents
# the trunk or the boulder, so branches never obstruct aiming at nearby props.
def deposit(site, index):
    p=site.get_actor_location()
    x,y=p.x,p.y
    rock=str(site.get_editor_property('ResourceType'))=='Stone'
    if str(site.get_required_tool())=='None':
        p.z=height(x,y)+60
        site.set_actor_location(p,False,True)
        return
    if height(x,y)<-140:
        # Move this coastal site to the dry bank on the same meridian.
        while height(x,y)<-140:
            y-=275
    if rock:
        mesh=load('Rocks/SM_MF_Rocks_'+'ABCD'[index%4])
        b=mesh.get_bounding_box()
        scale=1.13 if site.get_actor_label().endswith('_086') else .82+(index%6)*.065
        z=height(x,y)-(b.min.z+(.18*(b.max.z-b.min.z)))*scale
        offset=(b.min+b.max)*.5
        radius=.36*min(b.max.x-b.min.x,b.max.y-b.min.y)
        half=max(radius,(b.max.z-b.min.z)*.43)
    else:
        yard=abs(x)<4800 and abs(y)<4100
        family=('Birch','Ash','Birch','Linden')[index%4]
        variant='Medium' if yard or index%3 else 'Large'
        mesh=load('Trees/'+family+'/SM_MF_Trees'+family+variant+'_'+'ABC'[(index//4)%3])
        scale=(.94 if yard else 1.)*(.9+.05*(index%5))
        z=height(x,y)-7
        offset=V(0,0,169)
        radius=23 if variant=='Medium' else 33
        half=185
    site.set_actor_transform(u.Transform(location=V(x,y,z),rotation=u.Rotator(yaw=index*137.5%360),
        scale=V(scale,scale,scale)),False,True)
    for k,v in [('VisualMesh',mesh),('VisualMaterial',None),('HarvestCollisionOffset',offset),
                ('HarvestCollisionRadius',radius),('HarvestCollisionHalfHeight',half)]:
        site.set_editor_property(k,v)
    c=site.get_component_by_class(u.StaticMeshComponent)
    c.set_static_mesh(mesh)
    c.set_editor_property('override_materials',[])
    c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    site.restore_units(site.get_editor_property('RemainingUnits'))
    site.set_marker_hidden_in_game(True)
    # The visual is the actor root. A second local transform would also move the site.
    assert (site.get_actor_location()-V(x,y,z)).length()<.5,site.get_actor_label()
    assert site.get_editor_property('HarvestCollider').get_collision_enabled()==u.CollisionEnabled.QUERY_AND_PHYSICS

assert (root/'Content/Rylra/Maps/L_MeadowTerrain.umap').is_file()
assert not (root/'Content/Rylra/Maps/L_MeadowReach.umap').exists(), 'Only run once on a new station'
assert levels.load_level(source)
assert u.EditorLoadingAndSavingUtils.save_map(editor.get_editor_world(),target)
assert levels.load_level(target)
assert editor.get_editor_world().get_path_name().split('.')[0]==target
old=list(actors.get_all_level_actors())
count=0
for a in old:
    name=a.get_actor_label()
    if (isinstance(a,(u.Landscape,u.TextRenderActor)) or
        (a.get_class()==u.Actor.static_class() and a.get_component_by_class(u.InstancedStaticMeshComponent)) or
        name.startswith(('CoastalOcean','CoastalAtmo_NearSea','ShoreRock','ChannelBuoy','ImportedPierSection',
                         'CoastalRefine_Strand','CoastalRefine_Drift','CoastalRefine_Recovered','SR_coastal_cliff','SR_coast_line','SR_pine_roots'))):
        assert actors.destroy_actor(a),name
    elif isinstance(a,u.OutlandsResourceSite):
        deposit(a,count)
        count+=1
    elif name.startswith('SR_BeaconMast') and a.get_actor_location().x < -5000:
        p=a.get_actor_location()
        p.z=height(p.x,p.y)-42
        a.set_actor_location(p,False,True)
assert count>=95
sites=[a.get_actor_location() for a in actors.get_all_level_actors() if isinstance(a,u.OutlandsResourceSite)]
assert len({(round(p.x),round(p.y)) for p in sites})>=.97*len(sites)
# Two additional pier bays reach the bank here. The other four carry the original landing.
pier=next(a for a in actors.get_all_level_actors() if a.get_actor_label().startswith('SR_Breakwater'))
for i in (1,2):
    a=actors.duplicate_actor(pier,offset=V(0,-600*i,0))
    assert a
    a.set_actor_label('MR_Landing_'+str(i))
    a.set_actor_location(V(1800,6750-600*i,110),False,True)
assert u.OutlandsWorldBuilder.link_meadow()
assert levels.save_current_level()
u.log('Arc linked the MAWI landscape to the station with %d resources'%count)
