"""Author the maintenance works, forest and working shoreline in Rylra's own level.

This recipe only replaces objects with its own tag and the kit placeholders
from the original coast. It does not load, modify, or reset gameplay saves.
"""
from collections import defaultdict
from functools import lru_cache
import json
import math
from pathlib import Path
import random
import unreal as u

ROOT = Path(u.Paths.project_dir()).resolve()
assert (ROOT / 'Rylra.uproject').is_file()
SCANS = json.loads((ROOT/'Saved/Scans.json').read_text())
WORKS = json.loads((ROOT/'Saved/Works.json').read_text())
LEVEL = '/Game/Outlands/Maps/L_CoastalSurvival'
TAG = 'SaltReachKit'
V=u.Vector
rng=random.Random(97521)
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
assets=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
lib=u.EditorAssetLibrary
assert levels.load_level(LEVEL)
authored=[]
def height(x,y):
    return u.OutlandsWorldBuilder.coastal_height(x,y)
def rotation(yaw=0,pitch=0,roll=0):
    return u.Rotator(roll=roll,pitch=pitch,yaw=yaw)
def pose(x,y,z,yaw=0,scale=1):
    return u.Transform(location=V(x,y,z),rotation=rotation(yaw),scale=V(scale,scale,scale))
def mark(a,key,group):
    a.set_actor_label('SR_'+key+'_%04d'%len(authored))
    a.set_folder_path('Salt Reach/'+group)
    a.set_editor_property('tags',[TAG])
    authored.append(a)
    return a
@lru_cache(maxsize=None)
def model(key,i=0):
    path=WORKS['SM_'+key]['path'] if 'SM_'+key in WORKS else SCANS[key][i]['path']
    result=lib.load_asset(path)
    assert result, path
    return result
def fixed(key,x,y,z=0,yaw=0,scale=1.,collide=False,i=0,seat=True):
    mesh=model(key,i)
    if seat:
        z-=mesh.get_bounding_box().min.z*scale
    a=actors.spawn_actor_from_class(u.StaticMeshActor,V(x,y,z),rotation(yaw))
    mark(a,key,'Plant' if 'SM_'+key in WORKS else 'Props')
    c=a.get_component_by_class(u.StaticMeshComponent)
    c.set_static_mesh(mesh)
    a.set_actor_scale3d(V(scale,scale,scale))
    c.set_collision_enabled(u.CollisionEnabled.QUERY_AND_PHYSICS if collide else u.CollisionEnabled.NO_COLLISION)
    if collide:
        c.set_collision_profile_name('BlockAll')
    return a

def sign(text,x,y,z,size,yaw=180):
    a=actors.spawn_actor_from_class(u.TextRenderActor,V(x,y,z),rotation(yaw))
    c=a.get_component_by_class(u.TextRenderComponent)
    c.set_text(text)
    c.set_world_size(size)
    c.set_vertical_alignment(u.VerticalTextAligment.EVRTA_TEXT_CENTER)
    c.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)
    c.set_text_render_color(u.Color(r=228,g=213,b=170,a=255))
    return mark(a,'Lettering','Lettering')

def node(x,y,scale=1.,short=False):
    key='pine_sapling_medium' if short else 'pine_tree_01'
    mesh=model(key)
    z=height(x,y)-6
    a=actors.spawn_actor_from_class(u.OutlandsResourceSite,V(x,y,z))
    mark(a,'Pine','Harvest')
    for k,v in [('VisualMesh',mesh),('VisualMaterial',None),('ResourceType','Timber'),('RequiredTool','Axe'),
        ('RemainingUnits',44),('UnitsPerHarvest',11),('HarvestCollisionOffset',V(0,0,161)),
        ('HarvestCollisionRadius',26 if short else 39),('HarvestCollisionHalfHeight',182)]:
        a.set_editor_property(k,v)
    a.set_actor_transform(pose(x,y,z,rng.uniform(-180,180),scale),False,True)
    c=a.get_component_by_class(u.StaticMeshComponent)
    c.set_static_mesh(mesh)
    c.set_editor_property('override_materials',[])
    c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    a.restore_units(44)
    a.set_marker_hidden_in_game(True)
    assert a.get_editor_property('HarvestCollider').get_collision_enabled()==u.CollisionEnabled.QUERY_AND_PHYSICS

def source_meshes():
    # Open steel frames and the pump house need concave collision. A single hull
    # would turn the space beneath the bridge into an invisible wall.
    for key in ['EngineHall','TradeHouse','Breakwater','IntakeBridge','Separator','FreightCase','TidalPump','BeaconMast']:
        mesh=model(key)
        setup=mesh.get_editor_property('body_setup')
        setup.set_editor_property('collision_trace_flag',u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        lib.save_loaded_asset(mesh)
    for key in ['pine_tree_01','pine_sapling_medium']:
        mesh=model(key)
        if assets.get_lod_count(mesh) == 1:
            rules=[u.StaticMeshReductionSettings(percent_triangles=r,screen_size=s) for r,s in ((1,1),(.43,.58),(.12,.24),(.027,.09))]
            opts=u.StaticMeshReductionOptions(auto_compute_lod_screen_size=False,reduction_settings=rules)
            assert assets.set_lods(mesh,opts)==4
            lib.save_loaded_asset(mesh)

def clear():
    for a in list(actors.get_all_level_actors()):
        label=a.get_actor_label()
        if TAG in [str(t) for t in a.get_editor_property('tags')]:
            assert actors.destroy_actor(a)
        elif isinstance(a,u.StaticMeshActor) and (label.startswith(('BlueStack','RustStack','OchreStack','DockDeck','DockPile')) or
            label in ['BrokerSign','BrokerCounter','BrokerCanopy','BrokerPost']):
            assert actors.destroy_actor(a)
        elif label=='OutlandsPlayerStart':
            a.set_actor_rotation(rotation(19,-4),False)

def plant():
    fixed('IntakeBridge', -1520,-1570,0,0,1,True)
    sign('INTAKE    /    03',-1756,-1570,744,62)
    fixed('Separator', -735,-549,0,29,1.12,True)
    fixed('Separator', 264,-565,0,-19,.90,True)
    fixed('Separator', 730,510,0,132,1.30,True)
    fixed('Separator', 3050,1220,0,152,.79,True)
    fixed('EngineHall',1340,-3370,0,0,1,True)
    fixed('BeaconMast',3870,-3060,height(3870,-3060),0,1.23,True,seat=False)
    fixed('BeaconMast',-7230,4220,height(-7230,4220)-42,0,.85,True,seat=False)
    fixed('TidalPump', -2380,-985,0,14,1,True)
    fixed('TidalPump', -475,-2600,0,-5,1.08,True)
    fixed('TidalPump', 1360,-3330,0,0,1,True)
    fixed('TidalPump', 860,1970,0,179,1.2,True)
    fixed('overhead_crane',1400,-3340,288,0,1,False)
    fixed('TradeHouse',-3200,-850,30,0,.94,True).set_actor_scale3d(V(.94,.94,.70))
    sign('YARD    EXCHANGE',-3200,-1184,222,32,-90)
    for i,(x,y,z,yaw) in enumerate([(-2280,840,0,4),(-2280,840,261,4),(-3100,1150,0,-26),
        (1340,1220,0,91),(2150,-950,0,-9),(2920,430,0,78),(-700,1940,0,-4)]):
        fixed('FreightCase',x,y,z,yaw,1,True)
    for y in [6750,7350,7950,8550]:
        fixed('Breakwater',1800,y,110,0,1,True,seat=False)
    for i in range(17):
        x=-3900+i*464
        fixed('Road',x,-2110,1.8,0 if i%4 else 180,1,False,seat=False)
        if i<10:fixed('Grit',x,-1727,1.0,180*(i%2),1,False,seat=False)
    # Luminaires attach to the steel headers, leaving the roadway clear.
    for x,y,z,yaw in [(-1740,-830,574,-90),(-1740,-2320,574,-90),(-3200,-820,242,0),
                      (295,-3190,482,-90),(1520,-2850,420,-90),(3790,-2470,416,-180)]:
        fixed('industrial_caged_sconce',x,y,z,yaw,1,False)
        a=mark(actors.spawn_actor_from_class(u.PointLight,V(x,y,z-8)),'WorksLamp','Lights')
        a.set_editor_property('tags',[TAG,'OutlandsNightLight:Flood'])
        c=a.get_component_by_class(u.PointLightComponent)
        c.set_mobility(u.ComponentMobility.MOVABLE)
        c.set_editor_property('intensity',0.)
        c.set_editor_property('attenuation_radius',940.)
        c.set_editor_property('cast_shadows',False)
        c.set_light_color(u.LinearColor(r=.92,g=.65,b=.32,a=1) if y>-3000 else u.LinearColor(r=.36,g=.68,b=.87,a=1))
    for x,y,yaw in [(-3010,-2440,-10),(-1910,-1190,-74),(1020,-2470,37),(3130,990,33),(-860,2150,-126)]:
        fixed('utility_box_01',x,y,0,yaw,1.14,True)
        fixed('power_box_01',x-49,y+119,0,yaw,1.24)
    for x,y,yaw in [(-2940,-1460,39),(-2700,-2580,-11),(-1950,-865,-72),(-490,-2290,59),(2910,155,-110),(1050,2590,161)]:
        for key,dx,dy,dz,ang in [('barrel_03',0,0,0,16),('hand_truck',87,3,0,-25),
            ('metal_tool_chest',-56,72,0,24),('metal_toolbox',-56,73,65,20),
            ('plastic_bottle_gallon',-107,61,0,151),('rusted_wheel_rim_01',27,-36,0,77),
            ('industrial_pastic_container',-115,-10,0,10)]:
            if rng.random()<.16:continue
            fixed(key,x+dx,y+dy,dz+max(0,height(x,y)),yaw+ang)
    for key,x,y,z,yaw in [('vintage_radio_transceiver',-3370,-1113,132,-83),('medical_box',-3040,-1120,132,4),
        ('portable_generator',-3480,-1360,0,-34),('industrial_storage_cart',-2350,-2790,0,52),
        ('barrel_stove',-3590,-1280,0,80),('metal_tool_chest',-2780,-1110,0,-79),
        ('industrial_storage_cart',-1090,-720,0,-21),('metal_toolbox',1680,7740,120,24),
        ('wooden_bucket_01',1900,7400,120,9),('barrel_03',1740,8600,120,-61)]:
        fixed(key,x,y,z,yaw)
    for x,y in [(-2150,-1150),(-2580,-2320),(-560,340),(-1820,-760),(3210,1570),(2160,-620)]:
        for j in range(4):
            fixed('modular_industrial_pipes_01',x+27*j,y,2,j*25,1.3,False,j%3)
    # A break in each perimeter fence keeps the maintenance tracks accessible.
    for x,y,angle,count in [(-4590,-670,0,6),(-3970,-3670,90,8),(2250,1850,90,6),(3400,-580,0,6),(-1850,2500,90,4)]:
        for i in range(count):
            a=x+(i*192 if angle==90 else 0); b=y+(0 if angle==90 else i*192)
            h=max(0,height(a,b))
            fixed('modular_chainlink_fence',a,b,h,angle-90,1,True,12)
            fixed('modular_chainlink_fence',a+(96 if angle==90 else 0),b+(96 if angle==0 else 0),h,angle-90,1,False,4)
    fixed("modular_fire_escape",700,-2790,0,0,.88,True)
    fixed("garden_gloves_01",-3100,-1100,132,34)
    fixed("compost_bags",-2870,-1310,0,20,1,True)
    fixed("compost_bags",-2320,-2460,0,-5,.97,True)
    fixed("wooden_crate_01",-3110,-2510,0,17,1.1,True)
    fixed("rusted_spade_01",-3370,-1430,1,49)
    fixed("wooden_barrels_01",1630,7130,120,-4,.75,True)
    fixed("wooden_barrels_01",-2130,1210,0,77,1,True)
    fixed("rock_moss_set_01",-2390,-3110,-23,-4,.62)
    fixed("tree_stump_02",-4025,-1780,-7,-22,1.22)
    fixed("pine_roots",-3270,-2750,-3,93,1.2)
    fixed("pine_roots",-4140,-1670,-3,127,1.45)
    fixed("wooden_crate_01",-3320,-1350,0,14,.97,True)
    for x,y in [(-3600,-2570),(-3290,-2750),(-2100,-1170),(-1790,-2460),(1330,1360)]:
        fixed("sand_rocks_small_01",x,y,-5,rng.uniform(-36,36),.78)
    for x,y in [(-3500,-2410),(-3250,-1550),(-2450,-1220),(-1890,-990),(-1650,-2450),(1440,-920)]:
        fixed("shrub_02",x,y,0,rng.uniform(0,360),1.68,False,1)
    for x,y in [(-5200,-1500),(-3600,-3550),(2440,2960),(-700,3540),(-800,-4100)]:
        fixed("rock_moss_set_01",x,y,height(x,y)-17,rng.uniform(0,360),.8)

def landscape():
    for x,y in [(-3270,-2750),(-4130,-1640),(-2650,-2990),(-1720,-2790),(-2600,-225),(-2860,110),
            (-590,1450),(-4270,-3230),(-4050,-3000),(-575,430),(1770,1450),(4190,-2210)]:
        node(x,y,rng.uniform(.77,1.08),rng.random()<.35)
    for i in range(104):
        angle=rng.uniform(0,math.tau); r=rng.uniform(5570,16300)
        x,y=r*math.cos(angle),r*math.sin(angle)
        if y>3450 or math.hypot(x+2800,y+4900)<1900 or (abs(x+1600)<720 and y<-3500):continue
        node(x,y,rng.uniform(.76,1.4),i%3==1)
    batches=defaultdict(list)
    def group(key,index,x,y,z,scale,cull):
        batches[(key,index,cull)].append(pose(x,y,z,rng.uniform(0,360),scale))
    for i in range(850):
        angle=rng.uniform(0,math.tau); r=rng.uniform(9300,27800)
        x,y=r*math.cos(angle),r*math.sin(angle)
        if y>4500: continue
        group('pine_tree_01' if i%3 else 'pine_sapling_medium',0,x,y,height(x,y)-20,rng.uniform(.8,1.38),37500)
    for i in range(133):
        x=rng.uniform(-20800,20800)
        y=7200+1800*math.sin(x/6200)+450*math.sin(x/1800)-rng.uniform(-290,1680)
        if abs(x-1800)<840:continue
        key='coast_land_rocks_03' if i%4==0 else 'coast_rocks_05'
        group(key,0,x,y,height(x,y)-15,rng.uniform(.65,1.7),26000)
    for x,y,yaw,s in [(-11500,2550,35,2.1),(7790,3790,40,1.8),(10500,4240,75,1.6),
        (9200,-6620,81,2),(-8200,-9280,45,1.6),(-15300,-7900,-20,2.5)]:
        fixed('coastal_cliff_02',x,y,height(x,y)-920,yaw,s,True)
    for x in [-14500,-10200,-6000,-1650,5350,9250,14100,18600]:
        y=7200+1800*math.sin(x/6200)+450*math.sin(x/1800)
        fixed('coast_line_01',x,y+370,-143,rng.uniform(-13,13),.87,False,seat=False)
    for i in range(350):
        x=rng.uniform(-8500,9800)
        y=7200+1800*math.sin(x/6200)+450*math.sin(x/1800)-rng.uniform(240,2900)
        if abs(x-1800)<630:continue
        group('sand_rocks_small_01',0,x,y,height(x,y)-9,rng.uniform(.52,1.3),12800)
    for i in range(1950):
        x,y=rng.uniform(-11700,11700),rng.uniform(-13100,5400)
        if math.hypot(x+2800,y+4900)<1650:continue
        if -4850<x<4600 and -3500<y<2510: continue
        group('shrub_02',i%4,x,y,height(x,y)-3,rng.uniform(.7,1.65),15800)
    patches=[(-3730,-2435),(-3475,-1830),(-3230,-1390),(-2690,-2420),(-2400,-1310),(-2070,-2390),
             (-1840,-1090),(-3900,-1950),(-2090,-1740),(-790,-2040),(600,-2370),(-2940,2100)]
    patches.extend([(rng.uniform(-5400,5180),rng.uniform(-3500,4000)) for _ in range(255)])
    for i,(a,b) in enumerate(patches):
        for j in range(56):
            x,y=rng.gauss(a,94),rng.gauss(b,72)
            if abs(y+2110)<160 or (abs(x+3200)<460 and abs(y+850)<330):continue
            z=height(x,y)
            if z<-18:continue
            group('grass_medium_01',(1,2,3,4,7,8,10)[j%7],x,y,z-2,rng.uniform(1.12,2.28),10900)
        if i%3==0:group('dry_branches_medium_01',i%2,a,b,height(a,b)+1,1.35,9000)
        if i%4==0:group('nettle_plant',i%6,a,b,height(a,b)-1,2.25,8200)
        if i%5==0:group('shrub_02',i%4,a,b,height(a,b)-2,.72,11500)
    for i in range(140):
        x=rng.uniform(-4250,4150)
        y=rng.choice([-1,1])*rng.uniform(220,570)-2110
        if math.hypot(x+3200,y+850)<660:continue
        for j in range(8):
            group('grass_medium_01',rng.choice((1,2,4,8)),x+rng.gauss(0,51),y+rng.gauss(0,54),height(x,y),rng.uniform(1.1,2.15),9500)
    for i in range(60):
        x,y=rng.uniform(-9200,9900),rng.uniform(-10600,5100)
        if -4920<x<4600 and -6400<y<2500:continue
        group('dead_tree_trunk_02' if i%2 else 'tree_stump_01',0,x,y,height(x,y),rng.uniform(.63,1.32),12500)
    for (key,i,cull),values in batches.items():
        a=u.OutlandsWorldBuilder.create_vegetation_instances(model(key,i),values,'SR_'+key+'_'+str(i),cull)
        assert a
        mark(a,key,'Ground cover')
    return sum(map(len,batches.values()))

source_meshes()
clear()
plant()
instances=landscape()
assert len(authored)>200 and instances>5000
assert levels.save_current_level()
summary=dict(actors=len(authored),instances=instances,level=LEVEL)
(ROOT/'Saved/Dressing.json').write_text(json.dumps(summary,indent=2))
u.log('Rylra saved '+str(summary))
