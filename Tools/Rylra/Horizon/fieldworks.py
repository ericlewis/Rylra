"""Refit the Meadow Reach copy with the working yard and the destructible parts.

The original MAWI and coast maps are never written. Reruns replace only the
generated fieldwork set and keep the stable keys of the converted props.
"""
from pathlib import Path
from functools import lru_cache
from collections import Counter
from math import sin,cos,radians
import json,unreal as u

root=Path(u.Paths.project_dir()).resolve()
src=root/'Saved/Fieldworks'
yard=json.loads((src/'yard.json').read_text())
level='/Game/Rylra/Maps/L_MeadowReach'
folder='/Game/Rylra/Works/Fractures'
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
le=u.get_editor_subsystem(u.LevelEditorSubsystem)
worlds=u.get_editor_subsystem(u.UnrealEditorSubsystem)
V=u.Vector
@lru_cache(None)
def asset(path):
    a=u.EditorAssetLibrary.load_asset(path)
    assert a,path
    return a
def mesh(key):
    return asset(f'{folder}/Geometry/SM_{key}/StaticMeshes/SM_{key}')
def rot(yaw=0,pitch=0,roll=0):
    return u.Rotator(yaw=yaw,pitch=pitch,roll=roll)
def xyz(s):
    return V(*s) if isinstance(s,(list,tuple)) else V(s,s,s)
def tags(a):
    return {str(name) for name in a.get_editor_property('tags')}
def current(a):
    return a.get_path_name().split('.')[0]==level
def remove(a):
    assert current(a) and ed.destroy_actor(a)
def mark(a,name,group,tag):
    assert a and current(a)
    a.set_actor_label(name)
    a.set_folder_path('Meadow Reach/'+group)
    a.set_editor_property('tags',[tag])
def mute_glow(c):
    # Keep only the functional LED bar and the aircraft's position light.
    for n,k in enumerate(c.get_material_slot_names()):
        key=str(k).replace('Salt_','')
        if key in ('arc','ice','fire','display','shell','ceramic'):
            finish='alloy' if key in ('arc','shell','ceramic') else 'gasket'
            c.set_material(n,asset('/Game/Rylra/Horizon/Materials/M_Horizon_'+finish))

for key in ('Window','ImpactSlab'):asset(folder+'/GC_'+key)
for key in yard['triangles']:
    if '_Cell' not in key:mesh(key)
assert le.load_level(level)
assert worlds.get_editor_world().get_path_name().split('.')[0]==level
all_actors=list(ed.get_all_level_actors())
land=next(a for a in all_actors if isinstance(a,u.RylraMeadow))
assert any(isinstance(a,u.Landscape) for a in all_actors)
old=[a for a in all_actors if current(a)]
kept=[]
converted={}
parts={}
supply=[]
surveyors=[]
def part(key,model,pos,hp,surface='SHEET',yaw=0,scale=1,parents=(),group='Works',attitude=None,source=False):
    assert key not in parts,key
    assert hp>0
    angle=attitude if attitude is not None else rot(yaw)
    a=ed.spawn_actor_from_class(u.RylraBreakable,V(*pos),angle)
    mark(a,key,group,'FieldSource' if source else 'Fieldworks')
    c=a.get_component_by_class(u.StaticMeshComponent)
    c.set_static_mesh(mesh(model) if isinstance(model,str) else model)
    c.set_collision_profile_name('BlockAll')
    a.set_actor_scale3d(xyz(scale))
    a.set_editor_property('piece_id',key)
    a.set_editor_property('strength',hp)
    a.set_editor_property('surface',getattr(u.RylraSurface,surface))
    if parents: a.set_editor_property('supports',list(parents))
    if isinstance(model,str) and model in yard['groups']:
        a.set_editor_property('fracture',asset(folder+'/GC_'+model))
    parts[key]=a
    return a

def wood(key,prop,pos,hp=39,yaw=0,scale=1,parents=(),group='Field supplies'):
    path='/Game/ModularWoodenBuildings/StaticMeshes/'+prop
    return part(key,asset(path),pos,hp,'TIMBER',yaw,scale,parents,group)

def convert(a,surface,hp):
    key=a.get_actor_label()
    c=a.get_component_by_class(u.StaticMeshComponent)
    assert c and c.static_mesh,key
    p=a.get_actor_location()
    s=a.get_actor_scale3d()
    b=part(key,c.static_mesh,(p.x,p.y,p.z),hp,surface,scale=(s.x,s.y,s.z),attitude=a.get_actor_rotation(),source=True,group='Salvage')
    new=b.get_component_by_class(u.StaticMeshComponent)
    new.set_editor_property('override_materials',c.get_editor_property('override_materials'))
    converted[key]=b
    remove(a)
    b.set_actor_label(key)

for a in old:
    label=a.get_actor_label()
    t=tags(a)
    if 'Fieldworks' in t:
        remove(a)
        continue
    if 'FieldSource' in t:
        key=str(a.get_editor_property('piece_id'))
        parts[key]=converted[key]=a
        continue
    if isinstance(a,u.OutlandsLootSite):
        supply.append(a)
        mute_glow(a.get_component_by_class(u.StaticMeshComponent))
    if isinstance(a,u.PlayerStart) and label=='OutlandsPlayerStart':
        a.set_actor_rotation(rot(13,-1.5),True)
    if 'HorizonDressing' in t:
        if label.startswith('MR_Apron'):
            mute_glow(a.get_component_by_class(u.StaticMeshComponent))
            kept.append(a)
            continue
        if 'HorizonSurveyor' in t and a.get_actor_location().x==-470:
            surveyors.append(a)
            mute_glow(a.get_component_by_class(u.StaticMeshComponent))
            a.set_actor_scale3d(V(.335,.335,.335))
            continue
        remove(a)
        continue
    if not isinstance(a,u.StaticMeshActor):continue
    if label.startswith(('SR_EngineHall_','SR_IntakeBridge_','Barrier_')):
        remove(a)
        continue
    if label.startswith('SR_') and 'SaltReachKit' in t:
        k=label[3:].rsplit('_',1)[0]
        if k in ('Road','Grit','TradeHouse','Breakwater','sand_rocks_small_01','coast_land_rocks_03',
                 'coast_rocks_05','coastal_cliff_02','coast_line_01','garden_gloves_01','industrial_caged_sconce',
                 'dry_branches_medium_01','pine_roots','dead_tree_trunk_02','tree_stump_02','tree_stump_01','rock_moss_set_01'):
            continue
        if k in ('Separator','TidalPump','FreightCase','BeaconMast'):
            convert(a,'SHEET',dict(Separator=264,TidalPump=140,FreightCase=154,BeaconMast=250)[k])
        elif k in ('wooden_crate_01','wooden_barrels_01','wooden_bucket_01','compost_bags','rusted_spade_01'):
            convert(a,'TIMBER',34)
        elif k in ('shrub_02','wild_rooibos_bush','nettle_plant'):
            convert(a,'BRUSH',12)
        elif k in ('modular_chainlink_fence','modular_fire_escape','modular_industrial_pipes_01','overhead_crane',
            'hand_truck','industrial_storage_cart','industrial_pastic_container','power_box_01','plastic_bottle_gallon',
            'metal_tool_chest','metal_toolbox','rusted_wheel_rim_01','barrel_stove','barrel_03','portable_generator',
            'medical_box','utility_box_01','vintage_radio_transceiver'):
            convert(a,'SHEET',56 if k.startswith('modular') else 43 if k in ('utility_box_01','barrel_03') else 24)
    elif label.startswith(('SupplyCrate_','WeatheredBarrel_','CoastalRefine_ExtractionBarrier_')):
        convert(a,'TIMBER' if label.startswith('SupplyCrate_') else 'SHEET',38)
    elif label.startswith('CoastalRefine_Stock_') and label[-2:] in ('00','01','02','03'):
        convert(a,'TIMBER' if label[-2:] in ('00','01') else 'SHEET',33)
assert len(kept)==9 and len(supply)==16 and len(surveyors)==1,(len(kept),len(supply),len(surveyors))

# Give the shaft, railings and steps individual surfaces. The scan's
# single broad hull previously occluded all three adjacent windows.
escape,=[a for k,a in converted.items() if k.startswith('SR_modular_fire_escape_')]
stair=escape.get_component_by_class(u.StaticMeshComponent)
dst=folder+'/SM_ExteriorStairs'
if not u.EditorAssetLibrary.does_asset_exist(dst):
    assert u.EditorAssetLibrary.duplicate_asset(stair.static_mesh.get_path_name(),dst)
stairs=asset(dst)
setup=stairs.get_editor_property('body_setup')
if setup.get_editor_property('collision_trace_flag')!=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
    setup.set_editor_property('collision_trace_flag',u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert u.EditorAssetLibrary.save_loaded_asset(stairs,False)
stair.set_static_mesh(stairs)

# Tie stacked objects to their actual supports. The exposed deck is kept as
# the foundation of the trader and the nine permanent resupply points.
for key,a in converted.items():
    if key=='SR_FreightCase_0017':a.set_editor_property('supports',[converted['SR_FreightCase_0016']])
    if key.startswith('CoastalRefine_Stock_') and key.endswith('_01') and key[:-2]+'00' in converted:
        a.set_editor_property('supports',[converted[key[:-2]+'00']])
    if key.startswith('SR_metal_toolbox') and a.get_actor_location().z>45:
        under=[b for k,b in converted.items() if k.startswith('SR_metal_tool_chest') and (a.get_actor_location()-b.get_actor_location()).length()<95]
        if under:a.set_editor_property('supports',under)

def hall():
    # A 21 x 10 metre through-hall with individually replaceable skin,
    # independent glazing and five trusses. Keep the service aisle open.
    posts={}
    trusses=[]
    for i in range(5):
        x=290+i*525
        for side in (-1,1):
            posts[i,side]=part(f'Mill_Post_{i}_{side}','MillPost',(x,-3370+side*490,0),146)
        trusses.append(part(f'Mill_Truss_{i}','RoofTruss',(x,-3370,720),145,parents=(posts[i,-1],posts[i,1])))
    for i in range(8):
        x=290+262.5*(i+.5)
        bay=i//2
        for side in (-1,1):
            y=-3370+side*515
            face=180 if side==1 else 0
            hold=[posts[bay,side],posts[bay+1,side]]
            pair=trusses[bay:bay+2]
            name=f'Mill_{i}_{"N" if side==1 else "S"}'
            if i not in (3,4):
                part(name+'_Skirt','Wainscot',(x,y,146),64,yaw=face,parents=hold)
                casement=part(name+'_Lites','Casement',(x,y,386),53,yaw=face,parents=hold)
                part(name+'_Glass','Window',(x,y,386),6,'GLASS',face,parents=[casement])
            part(name+'_Head','Cladding',(x,y,589),56,yaw=face,parents=pair)
            part(name+'_Roof','RoofBay',(x,-3370+side*283,832),80,parents=pair,attitude=rot(180 if side==1 else 0,0,-18.7))
    for side in (-1,1):
        i=0 if side==-1 else 4
        x=1340+side*1060
        for bay in range(4):
            y=-3370+(bay-1.5)*251
            orient=side*90
            if bay in (0,3):
                post=posts[i, -1 if bay==0 else 1]
                part(f'Mill_{side}_End_{bay}','Wainscot',(x,y,146),70,yaw=orient,parents=[post])
                part(f'Mill_{side}_Infill_{bay}','Infill',(x,y,439),69,yaw=orient,parents=[post])
            part(f'Mill_{side}_Eave_{bay}','Cladding',(x,y,635),61,yaw=orient,scale=(1,1,.8),parents=[trusses[i]])
    for i in range(4):
        for side in (-1,1):
            if side==1 and i in (1,2):continue
            part(f'Mill_Pipe_{i}_{side}','Circulation',(555+i*525,-3370+side*417,0),86)
    for n,(i,side) in enumerate(((1,-1),(3,1))):
        part('Mill_Vent_'+str(n),'Stack',(290+i*525,-3370+side*245,835),130,parents=[trusses[i]])
    for key,a in converted.items():
        if key.startswith(('SR_overhead_crane','SR_modular_fire_escape')):
            a.set_editor_property('supports',[trusses[1],trusses[2]])
    part('Mill_Enamel','SignPlant',(1340,-2845,592),25,yaw=180,scale=(1.63,1,1.33),parents=[trusses[2]])

def intake():
    pair=[part('Intake_East','IntakeLeg',(-1520,-730,0),154),part('Intake_West','IntakeLeg',(-1520,-2410,0),154)]
    bridge=part('Intake_Crossing','IntakeTrestle',(-1520,-1570,697),155,parents=pair)
    part('Intake_Sign','SignIntake',(-1756,-1570,756),32,yaw=-90,scale=(2.68,1,1.68),parents=[bridge])
    part('Exchange_Sign','SignExchange',(-3200,-1202,230),30,scale=(1.83,1,.96))
    part('Yard_Dust','SignToxic',(3090,-2330,104),25,yaw=-90,scale=.68)
    for key,x,y,yaw in [('East',-1050,-2600,90),('Plant',800,-2650,90),('Weir',3950,-1200,0),
            ('Drain',3500,1600,0),('Gate',-2440,-1510,0),('South',-1880,-2760,7),('North',-2340,1980,90)]:
        base=part(key+'_Feet','BarrierFeet',(x,y,24),110,'MASONRY',yaw)
        panel=part(key+'_Slab','ImpactSlab',(x,y,76),70,'MASONRY',yaw,parents=[base])
        part(key+'_Cap','BarrierCap',(x,y,127),23,yaw=yaw,parents=[panel])
    for key,x,y,yaw in [('Gate_A',-2820,-1572,-11),('Gate_B',-2560,-1574,9),('Return',-1800,-2707,5),
                         ('Stack',-2585,1135,175),('East',1070,-2610,-8),('Far',2770,1360,90)]:
        part('Drum_'+key,'PressureDrum',(x,y,3),17,'FUEL',yaw)
    for i,x in enumerate((-4065,-3315)):
        timber=wood('Trail_Post_'+str(i),'WoodPlanks/SM_WoodPost_03',(x,-3670,-15),59,scale=(1,1,.81),group='Trail')
        if not i:part('Trailboard','SignTrail',(x,-3650,222),30,yaw=180,scale=.78,parents=[timber],group='Trail')

def depots():
    for site in supply:
        name=str(site.get_editor_property('outpost'))
        if name=='None':continue
        p=site.get_actor_location()
        yaw=site.get_actor_rotation().yaw
        c,s=cos(radians(yaw)),sin(radians(yaw))
        key='Depot_'+name.replace(' ','')
        def at(x,y,z=0):return (p.x+c*x-s*y,p.y+s*x+c*y,p.z+z)
        posts=[]
        for i,side in enumerate((-1,1)):
            post=wood(key+'_Post'+str(i),'WoodPlanks/SM_WoodPost_03',at(320,side*178,-20),54,yaw,scale=(1,1,.80))
            posts.append(post)
            wood(key+'_Barrel'+str(i),'Props/WoodBarrel_01a/SM_WoodBarrel_01a',at(172,side*190),25,yaw+side*13)
        for i in range(8):
            wood(key+'_Panel'+str(i),'WoodPlanks/SM_Plank3m_0'+str(3+i%2),at(320,0,48+i*30),17,yaw,scale=(1.07,1.12,1.25),parents=posts).set_actor_rotation(rot(yaw,90,0),True)
        part(key+'_Marker','SignSupplies',at(301,0,236),21,yaw=yaw-90,scale=1.08,parents=posts,group='Field supplies')
        bottom=wood(key+'_Chest','Props/WoodCrate/SM_WoodCrate_01b',at(33,177),24,yaw-6,scale=1.7)
        wood(key+'_Top','Props/WoodCrate/SM_WoodCrate_01b',at(30,175,50),23,yaw+3,scale=1.26,parents=[bottom])
        # A single warm lantern for finding the station in rain or darkness.
        lamp=ed.spawn_actor_from_class(u.PointLight,V(*at(95,-30,179)),rot())
        mark(lamp,key+'_Light','Field supplies','Fieldworks')
        lamp.set_editor_property('tags',['Fieldworks','OutlandsNightLight:Lantern'])
        comp=lamp.get_component_by_class(u.PointLightComponent)
        comp.set_mobility(u.ComponentMobility.MOVABLE)
        comp.set_editor_property('intensity',0.)
        comp.set_editor_property('attenuation_radius',652.)
        comp.set_editor_property('cast_shadows',False)
        comp.set_light_color(u.LinearColor(r=1,g=.54,b=.24,a=1))

hall()
intake()
depots()
assert len(parts)>300 and len(converted)>75
for name,a in parts.items():
    assert a.get_actor_scale3d().x>0
    assert name==str(a.get_editor_property('piece_id'))
    assert a.get_component_by_class(u.StaticMeshComponent).static_mesh
    assert all(b in parts.values() for b in a.get_editor_property('supports'))
assert le.save_current_level()
report={'total':len(parts),'salvage':len(converted),
        'materials':dict(Counter(str(a.get_editor_property('surface')).split('.')[-1].split(':')[0] for a in parts.values())),
        'supported':sum(bool(a.get_editor_property('supports')) for a in parts.values()),
        'fracture_collections':sum(bool(a.get_editor_property('fracture')) for a in parts.values())}
(src/'scene.json').write_text(json.dumps(report,indent=2))
u.log('Arc yard saved '+str(report))
