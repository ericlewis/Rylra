"""Fit the intake and trail opening, then rebuild the tagged Horizon kit in Meadow Reach."""
from math import sin,cos,radians
from functools import lru_cache
from pathlib import Path
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
level='/Game/Rylra/Maps/L_MeadowReach'
le=u.get_editor_subsystem(u.LevelEditorSubsystem)
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
worlds=u.get_editor_subsystem(u.UnrealEditorSubsystem)
assert le.load_level(level)
assert worlds.get_editor_world().get_path_name().split('.')[0]==level
all_actors=list(ed.get_all_level_actors())
assert any(isinstance(a,u.RylraMeadow) for a in all_actors)
assert any(isinstance(a,u.Landscape) for a in all_actors)
tag='HorizonDressing'
crossing={'SR_modular_chainlink_fence_%04d'%i for i in range(158,164)}
crossing.add('SR_rock_moss_set_01_0230')
for a in all_actors:
    # Leave a clear pedestrian route through the original perimeter on this copy.
    if a.get_actor_label() in crossing:
        assert a.get_path_name().split('.')[0]==level
        assert ed.destroy_actor(a)
        continue
    if isinstance(a,u.PlayerStart) and a.get_actor_label()=='OutlandsPlayerStart':
        a.set_actor_rotation(u.Rotator(yaw=13.5,pitch=5,roll=0),True)
    if tag in [str(k) for k in a.get_editor_property('tags')]:
        assert a.get_path_name().split('.')[0]==level
        assert ed.destroy_actor(a)

V=u.Vector
def rotation(yaw=0,pitch=0,roll=0):
    return u.Rotator(roll=roll,pitch=pitch,yaw=yaw)
def mark(a,group,key,extra=None):
    assert a and a.get_path_name().split('.')[0]==level
    a.set_actor_label('MR_'+key+'_%03d'%len(placed))
    a.set_folder_path('Meadow Reach/'+group)
    a.set_editor_property('tags',[tag]+([extra] if extra else []))
    placed.append(a)
    return a
placed=[]
@lru_cache(None)
def mesh(key):
    m=u.load_asset('/Game/Rylra/Horizon/Kit/SM_'+key+'/StaticMeshes/SM_'+key)
    assert m,key
    return m
solid={'Cradle','SkyPier','Skyway','BreakwaterTower','Telemetry','Guidepost','Trailhead','Supply','LinkMast','Apron'}
for key in sorted(solid):
    m=mesh(key)
    body=m.get_editor_property('body_setup')
    assert body,key
    if body.get_editor_property('collision_trace_flag')!=u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
        body.set_editor_property('collision_trace_flag',u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        assert u.EditorAssetLibrary.save_loaded_asset(m,False)
def fixed(key,x,y,z,yaw=0,scale=1,group='Intake',pitch=0,roll=0,move=None,shadow=True):
    a=ed.spawn_actor_from_class(u.StaticMeshActor,V(x,y,z),rotation(yaw,pitch,roll))
    mark(a,group,key,move)
    c=a.get_component_by_class(u.StaticMeshComponent)
    if move:c.set_mobility(u.ComponentMobility.MOVABLE)
    c.set_static_mesh(mesh(key))
    c.set_cast_shadow(shadow)
    c.set_collision_profile_name('BlockAll' if key in solid else 'NoCollision')
    a.set_actor_scale3d(V(*scale) if isinstance(scale,tuple) else V(scale,scale,scale))
    return a
def light(x,y,z,radius,color,kind='Flood'):
    a=ed.spawn_actor_from_class(u.PointLight,V(x,y,z))
    mark(a,'Practical lights','Lamp','OutlandsNightLight:'+kind)
    c=a.get_component_by_class(u.PointLightComponent)
    c.set_mobility(u.ComponentMobility.MOVABLE)
    c.set_editor_property('intensity',0.)
    c.set_editor_property('attenuation_radius',radius)
    c.set_editor_property('cast_shadows',False)
    c.set_light_color(u.LinearColor(r=color[0],g=color[1],b=color[2],a=1))

def intake():
    fixed('Lock03',-1520,-1570,0)
    fixed('Trailhead',-3686,-3670,0,-90)
    light(-3686,-3690,254,520,(.17,.65,1.))
    fixed('Exchange',-3200,-1182,28,90)
    for data in [(-735,-549,0,29,1.12),(264,-565,0,-19,.90),(730,510,0,132,1.30),(3050,1220,0,152,.79)]:
        fixed('Condenser',*data)
    for i in range(17):fixed('Lane',-3900+464*i,-2110,4.0,shadow=False)
    for x,y,angle in [(-2930,-2548,-14),(-2080,-1710,14),(477,-2454,-20),(2100,-1664,20),(1300,1731,86),(3960,-1703,165)]:
        fixed('Guidepost',x,y,1,angle)
    for x,y,angle in [(-3600,-1320,93),(-1767,-794,20),(232,-3050,-18),(2808,-2408,-16),(550,1740,111)]:
        fixed('Telemetry',x,y,0,angle)
    for x,y,z in [(-1490,-1685,526),(-3650,-1280,219),(-2020,-2330,166),
                  (300,-2454,245),(3750,-1900,360),(-572,-470,423),(447,-570,490)]:
        light(x,y,z,685,(.12,.78,1.))
    for x,y,z in [(1610,-2900,475),(790,410,625),(2080,-1640,276)]:
        light(x,y,z,742,(1.,.18,.041))
    # Bounce the two nearest running lights off the suit as the shift starts.
    light(-3860,-2310,106,435,(.12,.60,.91),'Lantern')
    light(-3930,-1910,161,546,(1.,.43,.22),'Lantern')

def skyline():
    # The horizon ring is seen obliquely from the meadow. Its six shutters turn
    # independently inside the housing. The base continues below the water table.
    fixed('Cradle',23000,20000,-105,38,group='Collector')
    for k in ('Collector','Inductor'):
        fixed(k,23000,20000,8780,38,1,'Collector',roll=10,move='HorizonRotor' if k=='Inductor' else None)
    # The guideway runs clear of the collector and the intake tower.
    for i in range(-5,9):
        x=i*4000+530
        fixed('Skyway',x,11930,2870,0,1,'Transit')
        if i%2==0:fixed('SkyPier',x,11930,2724,0,1,'Transit')
    for i in range(8):
        y=i*4000-19100
        fixed('Skyway',31860,y,4500,90,1,'Transit')
        if i%2:fixed('SkyPier',31860,y,4354,90,1,'Transit')
    for x,y,z,yaw,run,tag_name in [(6530,11930,3046,0,24000,'ValleyLine'),(31860,-5100,4676,90,12000,'RidgeLine')]:
        fixed('Shuttle',x,y,z,yaw,1,'Transit',move=tag_name)
        for side in (-1,1):
            fixed('Terminal',x+side*run*cos(radians(yaw)),y+side*run*sin(radians(yaw)),z-30,yaw,1,'Transit')
    # A small set of City Sample bays is instanced over the insulated cores.
    districts=['CHJ','SFC']
    faces=[[],[]]
    towers=[(15500,7380,12,.96),(18300,9800,12,.75),(25250,-8700,28,1.38),
            (34600,-7400,28,1.75),(29900,-13700,28,.84),(37200,3150,11,1.15),
            (36800,20300,8,1.04),(34200,26730,8,1.44),(12900,28900,-26,1.31),
            (-15700,19200,12,1.06),(-19800,17700,12,.76),(-24000,-27900,40,1.20)]
    for i,(x,y,yaw,scale) in enumerate(towers):
        fixed('BreakwaterTower',x,y,-340,yaw,scale,'District')
        if i not in (0,1,2,3,5,8): continue
        for side in range(4):
            angle=yaw+90*side
            co,si=cos(radians(angle)),sin(radians(angle))
            for col in range(12):
                dx,dy=1189,150*(col-5)
                for floor in range(22):
                    if floor in (6,7,12,13):continue
                    faces[i%2].append(u.Transform(location=V(x+(dx*co-dy*si)*scale,y+(dy*co+dx*si)*scale,(80+400*floor)*scale-340),
                        rotation=rotation(angle),scale=V(scale,scale,scale)))
    for district,transforms in zip(districts,faces):
        base='/Game/CitySampleBuildings/Building/'+district[:2]+'/'+district[-1]+'/Kit_Bldg_'+district+'_L2_A/Mesh/'
        curtain=u.load_asset(base+'SM_BLDG_'+district+'_L2_A1_Wall_01_N1')
        assert curtain
        h=mark(u.OutlandsWorldBuilder.create_vegetation_instances(curtain,transforms,'Fenestration',99000),'District',district)
        c=h.get_component_by_class(u.InstancedStaticMeshComponent)
        for i,key in enumerate(c.get_material_slot_names()):
            mat=u.load_asset('/Game/Rylra/Horizon/Materials/M_Horizon_'+('glass' if 'glass' in str(key).lower() else 'alloy'))
            assert mat
            c.set_material(i,mat)
        u.log('Arc '+district+' curtain wall count '+str(c.get_instance_count()))

def sky():
    for k in ('Pelagos','Belts'):
        fixed(k,124000,-43700,43200,0,3.08,'Orbital',pitch=10,roll=-21,shadow=False)
    fixed('PolarSky',0,0,-1800,0,35,'Orbital',shadow=False)
    for x,y,z,yaw,scale in [(-470,-1570,492,4,.63),(-2370,1820,770,164,.71),(2690,-3410,912,33,.95),
                           (1780,7220,860,96,1.),(7990,6060,1820,118,1.5)]:
        fixed('Surveyor',x,y,z,yaw,scale,'Survey',move='HorizonSurveyor')

def supply_stations():
    terrain=next(a for a in all_actors if isinstance(a,u.RylraMeadow))
    caches=[a for a in all_actors if isinstance(a,u.OutlandsLootSite)]
    def supply(a,position,yaw):
        a.set_editor_property('VisualMesh',mesh('Supply'))
        a.set_editor_property('VisualMaterial',None)
        a.set_actor_transform(u.Transform(location=position,rotation=rotation(yaw),scale=V(1,1,1)),False,True)
        c=a.get_component_by_class(u.StaticMeshComponent)
        c.set_static_mesh(mesh('Supply'))
        c.set_editor_property('override_materials',[])
        c.set_collision_profile_name('BlockAll')
        a.set_marker_hidden_in_game(True)
    for a in caches:
        if a.get_actor_label().startswith('LootCache_'):
            p=a.get_actor_location()
            p.z=terrain.surface_at(p)
            supply(a,p,0)
    # Surveyed dry clearings across the forest. Retain gameplay actors by name
    # across art rebuilds so their stock continues to round-trip through the save.
    anchors=[('High Fen',594,432,42),('Split Ridge',775,-376,0),('Birch',685,-890,-74),
             ('Weir',20,-1028,-90),('Cinder',-560,-829,-133),('Loam',-900,-314,180),
             ('Delta',-570,462,141),('Narrows',-68,300,89),('West Pool',120,-340,-61)]
    stands=[c for a in ed.get_all_level_actors() if isinstance(a,u.InstancedFoliageActor)
            for c in a.get_components_by_class(u.InstancedStaticMeshComponent) if c.static_mesh and c.get_instance_count()]
    assert stands
    for i,(name,x,y,yaw) in enumerate(anchors):
        p=V(x*100,y*100,0)
        p.z=terrain.surface_at(p)
        assert p.z>-100,name
        c,s=cos(radians(yaw)),sin(radians(yaw))
        vegetation=[]
        for stand in stands:
            for n in stand.get_instances_overlapping_sphere(p,1250,True):
                point=stand.get_instance_transform(n,world_space=True).translation
                vegetation.append(point)
        def clearance(q):
            mid=q+V(132*c,132*s,0)
            nearest=min([(v.x-mid.x)**2+(v.y-mid.y)**2 for v in vegetation]+[875**2])**.5
            return nearest-.38*(q-p).length()-2*abs(terrain.surface_at(q)-p.z)
        # Move the pad within the clearing instead of cutting through undergrowth.
        p=max([p+V(dx,dy,0) for dx in range(-400,401,100) for dy in range(-400,401,100)],key=clearance)
        p.z=terrain.surface_at(p)
        u.log('Arc depot %s at %d %d %d, clearance %d'%(name,p.x,p.y,p.z,clearance(p)))
        fixed('Apron',p.x,p.y,p.z,yaw,1,'Field supplies')
        p.z+=18
        a=next((c for c in caches if str(c.get_editor_property('Outpost'))==name),None)
        if a is None:
            a=ed.spawn_actor_from_class(u.OutlandsLootSite,p)
            a.set_actor_label('MR_Depot_'+name.replace(' ',''))
            a.set_folder_path('Meadow Reach/Field supplies')
            a.set_editor_property('Outpost',name)
        supply(a,p,yaw)
        def at(key,u,v,scale=1.,heading=0):
            q=V(p.x+c*u-s*v,p.y+s*u+c*v,0)
            return fixed(key,q.x,q.y,p.z,yaw+heading,scale,'Field supplies')
        at('LinkMast',315,17,1.14 if i%2 else 1)
        at('Telemetry',149,-242,.84,24)
        at('Guidepost',134,240,.84,-21)
        light(p.x+150*c,p.y+150*s,p.z+207,540,(.12,.67,.82))
    assert len([a for a in ed.get_all_level_actors() if isinstance(a,u.OutlandsLootSite)])==16

intake()
skyline()
sky()
supply_stations()
assert le.save_current_level()
u.log('Arc Horizon station saved with %d additional actors'%len(placed))
