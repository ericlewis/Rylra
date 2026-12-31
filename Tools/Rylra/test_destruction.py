"""Rendered damage checks in a disposable world, with real weapon and tool inputs.

Positions, resources and time are staged. All breakage is applied by the game.
"""
from pathlib import Path
from shutil import copyfile
import json, re, sys, time, traceback
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
sys.path.insert(0,str(root/'Tools/Rylra'))
import validate_construction as build
from approach import ground_z
args=u.SystemLibrary.get_command_line()
slot=re.search(r'(?i)(?:^|\s)-OutlandsSaveSlot=(Rylra_Automation_[\w-]+)(?:\s|$)',args).group(1)
assert not u.GameplayStatics.does_save_game_exist(slot,0),slot
folder=root/'Saved/Checks'/slot
folder.mkdir(parents=True,exist_ok=False)
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
ed=u.get_editor_subsystem(u.UnrealEditorSubsystem)
api=u.OutlandsPlaytestLibrary
V=u.Vector
game=u.GameplayStatics
started=time.monotonic()
checks=[]
evidence={}
snaps=[]

def report(status='running',err=None):
    (folder/'destruction.json').write_text(json.dumps(dict(status=status,checks=checks,measurements=evidence,views=snaps,error=err),indent=2))
def passed(label):
    checks.append(label)
    u.log('Rylra destruction pass '+label)
    report()
def world():
    global w,p,pawn,bag,field,weapon,camera,mode,props,build_tool
    while True:
        w=ed.get_game_world()
        p=game.get_player_controller(w,0) if w else None
        if isinstance(p,u.OutlandsPlayerController) and p.get_controlled_pawn():
            bag=p.get_component_by_class(u.OutlandsSurvivalComponent)
            if bag and bag.is_world_ready():break
        yield
    assert bag.get_save_slot()==slot
    u.SystemLibrary.execute_console_command(w,'Slate.bAllowThrottling 0')
    p.set_ignore_look_input(True)
    mode=game.get_game_mode(w)
    mode.get_raider_director().set_patrols_paused(True)
    pawn=p.get_controlled_pawn()
    field=p.get_component_by_class(u.RylraFieldComponent)
    weapon=p.get_component_by_class(u.OutlandsWeaponComponent)
    build_tool=p.get_component_by_class(u.OutlandsConstructionComponent)
    camera=p.get_editor_property('player_camera_manager')
    actors=game.get_all_actors_of_class(w,u.RylraBreakable)
    props={str(a.get_editor_property('piece_id')):a for a in actors}
    assert len(props)==len(actors) and len(props)>300
    yield from wait(1.)
def wait(seconds):
    until=game.get_time_seconds(w)+seconds
    while game.get_time_seconds(w)<until:yield
def shot(name):
    assert api.record_game_view(p,slot,len(snaps))
    (root/'Saved/Reels'/slot/('%05d.png'%len(snaps))).rename(folder/(name+'.png'))
    snaps.append(name)
def tap(key):
    api.send_key(p,key,True)
    api.send_key(p,key,False)
def trace(a,b):
    return api.trace_distance(p,V(*a),V(*b),[pawn])
def count(item):
    return bag.get_item_count(item)
def damage():
    return {str(k):round(value,3) for k,value in field.get_field_state().environment.items()}
def sites(kind):
    return [s for s in field.get_field_state().sites if str(s.kind)==kind]
def pieces(name):
    return [a for a in build.buildings(w) if a.get_record().piece==build.PIECES[name]]
def first(person):
    if p.is_first_person()!=person:
        tap('P')
        yield from wait(.42)
    assert p.is_first_person()==person
def aim(xyz,where,person=True):
    yield from first(person)
    build.move(pawn,V(*xyz))
    p.set_control_rotation(u.MathLibrary.find_look_at_rotation(V(*xyz),V(*where)))
    yield from wait(.45)
    for _ in range(6 if not person else 2):
        p.set_control_rotation(u.MathLibrary.find_look_at_rotation(camera.get_camera_location(),V(*where)))
        yield from wait(.1)
def shoot(seconds=.08):
    before=weapon.get_loaded_ammo()
    api.send_key(p,'LeftMouseButton',True)
    yield from wait(seconds)
    api.send_key(p,'LeftMouseButton',False)
    yield from wait(.08)
    assert weapon.get_loaded_ammo()<before,(before,weapon.get_loaded_ammo())
def swing():
    tool=p.get_component_by_class(u.OutlandsHarvestComponent)
    tap('LeftMouseButton')
    assert tool.is_swinging()
    yield from wait(.96)
def shards():
    return list(game.get_all_actors_with_tag(w,'RylraFracture'))
def measure(key,shard_count=15):
    running=shards()
    assert running,('expected Geometry Collection',key,damage())
    body=running[0]
    positions=u.OutlandsWorldBuilder.shard_positions(body)
    assert len(positions)==shard_count+1,(key,len(positions))
    yield from wait(.27)
    after=u.OutlandsWorldBuilder.shard_positions(body)
    moved=[round((a-b).length(),2) for a,b in zip(positions,after)]
    # A rigid translation alone would not change any pairwise distance.
    separation=max(abs((a-b).length()-(c-d).length())
        for a,c in zip(positions,after) for b,d in zip(positions,after))
    evidence[key]=dict(moved_cm=moved,max_change_in_spacing_cm=round(separation,2))
    report()
    assert sum(d>2 for d in moved)>2 and separation>2,(key,moved,separation)

def mill_blast():
    # Matched, disposable starting points for measure_app.sh. Keep the original
    # game state in memory so the following weapon tests get an intact yard.
    assert bag.save_world()
    initial=game.load_game_from_slot(slot,0)
    assert initial
    x=1733.75
    site=(x,-2700,0)
    stage=(x,-2530,102)
    watch=(x-132,-1860,102)
    bag.add_item('Breaker',1)
    yield from aim(stage,site,False)
    assert field.place_site('Breaker',V(*site),0)
    for condition in ('control','armed'):
        if condition=='armed':
            yield from aim(stage,site,False)
            assert field.use_site()
        yield from aim(watch,(x,-2855,182),False)
        assert sites('Breaker')[0].active==(condition=='armed')
        mode.set_time_of_day_hours(9.95)
        shot('pump-'+condition)
        assert bag.save_world()
        copyfile(root/'Saved/SaveGames'/(slot+'.sav'),folder/(condition+'.sav'))
    delay=sites('Breaker')[0].fuel
    assert 2<delay<5
    yield from wait(delay+.14)
    assert not sites('Breaker') and props['Mill_5_N_Skirt'].is_broken()
    yield from wait(.48)
    shot('pump-active')
    broken=sorted(k for k,hp in damage().items() if hp==0)
    assert all(f'Mill_{i}_N_{part}' in broken for i in (5,6) for part in ('Skirt','Glass','Lites'))
    assert 0<damage()['Mill_7_N_Skirt']<64 and len(shards())==4
    evidence['pump_hall']=dict(seconds_to_break=round(delay,3),damaged=damage(),live_sets=len(shards()))
    yield from wait(3.)
    shot('pump-debris')
    assert game.save_game_to_slot(initial,slot,0) and bag.load_world()
    yield from wait(.75)
    assert not shards() and not damage() and not sites('Breaker') and not props['Mill_5_N_Skirt'].is_broken()
    passed('The pulse breaks two steel bays and their windows, leaves the third partially damaged and restores cleanly')

def meadow_tree():
    return next((a for a in game.get_all_actors_of_class(w,u.OutlandsResourceSite)
                 if a.get_name()=='MF_-9020_-3098'),None)

def fell_tree():
    # Start outside the 4.25 metre promotion radius. The first real impact
    # must promote the correct MAWI instance before the tree can take damage.
    x,y=-9020,-3098
    target=(x,y+5,ground_z(p,x,y)+107)
    tap('Three')
    timber=count('Timber')
    ammo=weapon.get_loaded_ammo()
    yield from aim((x-740,y,ground_z(p,x-740,y)+100),target)
    api.send_key(p,'RightMouseButton',True)
    yield from wait(.55)
    assert not meadow_tree() and ammo>=15
    shot('stand')
    # Shots use the equipped weapon's real spread. Count misses against ammo
    # and re-aim at the trunk until the first impact on that exact instance.
    for _ in range(4):
        p.set_control_rotation(u.MathLibrary.find_look_at_rotation(camera.get_camera_location(),V(*target)))
        yield from wait(.12)
        yield from shoot(.062)
        yield from wait(.35)
        if meadow_tree():break
    tree=meadow_tree()
    assert tree and 0<tree.remaining_units<44,(tree,ammo,weapon.get_loaded_ammo())
    first_hit=tree.remaining_units
    first_hit_round=ammo-weapon.get_loaded_ammo()
    while tree.remaining_units and weapon.get_loaded_ammo():
        p.set_control_rotation(u.MathLibrary.find_look_at_rotation(camera.get_camera_location(),V(*target)))
        yield from wait(.11)
        yield from shoot(.24)
        yield from wait(.23)
    assert tree.remaining_units==0 and count('Timber')==timber
    api.send_key(p,'RightMouseButton',False)
    shot('fall')
    yield from wait(1.)
    shot('clearing')
    evidence['forest']=dict(first_contact=first_hit,first_hit_round=first_hit_round,
                            rounds=ammo-weapon.get_loaded_ammo(),timber_gained=count('Timber')-timber)
    assert evidence['forest']['rounds']>=15
    passed('A distant MAWI tree takes individual rifle hits, falls and awards no harvesting resources')

def run():
    assert level.load_level('/Game/Rylra/Maps/L_MeadowReach')
    assert api.begin_play_window(1600,900)
    yield from world()
    mode.set_time_of_day_hours(9.9)
    yield from wait(4)
    evidence['interactive_pieces']=len(props)
    evidence['initial_collections']=len([a for a in props.values() if a.get_editor_property('fracture')])
    assert evidence['initial_collections']>=87 and not shards()
    assert not damage()
    passed('Distinct environment IDs, intact cover and no live fracture actors on arrival')
    yield from mill_blast()
    tap('Three')
    yield from aim((-2440,-2005,102),(-2440,-1510,84))
    ray=((-2440,-1690,83),(-2440,-1380,83))
    assert 145<trace(*ray)<198,trace(*ray)
    assert bag.save_world()
    shot('concrete')
    yield from shoot(.15)
    hp=damage().get('Gate_Slab')
    assert hp and 0<hp<70,damage()
    assert not props['Gate_Slab'].is_broken()
    assert bag.save_world()
    yield from shoot(.20)
    assert damage().get('Gate_Slab',100)<hp
    assert bag.load_world()
    yield from wait(.63)
    assert damage()['Gate_Slab']==hp
    passed('Rifle rounds consume ammo, damage concrete on contact and reload exact partial damage')
    tap('Two')
    yield from aim((-2440,-1698,100),(-2440,-1510,69))
    for _ in range(5):
        if props['Gate_Slab'].is_broken():break
        if damage()['Gate_Slab']<=19:
            assert bag.save_world()  # keep the intact, weakened cover before the five-second autosave
            tap('LeftMouseButton')
            yield from wait(.38)
            break
        yield from swing()
    assert props['Gate_Slab'].is_broken() and props['Gate_Cap'].is_broken()
    assert not props['Gate_Feet'].is_broken()
    shot('fracture')
    yield from measure('concrete')
    assert trace(*ray)<0,trace(*ray)
    assert bag.load_world()
    yield from wait(.55)
    assert not props['Gate_Slab'].is_broken() and not props['Gate_Cap'].is_broken() and not shards()
    assert trace(*ray)>0
    passed('Pick contact removes panel and top rail, simulated concrete separates, F9 restores collision and clears transient debris')
    tap('Three')
    yield from aim((-2780,-2380,100),(-2820,-1572,51))
    shot('drums')
    before=weapon.get_loaded_ammo()
    for _ in range(5):
        yield from shoot(.062)
        if props['Drum_Gate_A'].is_broken():break
        yield from wait(.29)
        p.set_control_rotation(u.MathLibrary.find_look_at_rotation(camera.get_camera_location(),V(-2820,-1572,51)))
        yield from wait(.12)
    u.log('Arc blast contacts '+str(damage())+' rounds '+str(before-weapon.get_loaded_ammo()))
    assert props['Drum_Gate_A'].is_broken() and props['Drum_Gate_B'].is_broken(),damage()
    assert props['Gate_Slab'].is_broken() and trace(*ray)<0,damage()
    bursts=game.get_all_actors_of_class(w,u.RylraBlast)
    assert len(bursts)==2,len(bursts)
    systems=[c for a in bursts for c in a.get_components_by_class(u.NiagaraComponent)]
    for _ in range(110):
        if all(c.is_active() for c in systems):break
        yield
    assert len(systems)==4 and all(c.is_active() for c in systems)
    evidence['niagara']=sorted({c.get_asset().get_path_name() for c in systems})
    assert all(path.startswith('/Game/M5VFXVOL2/Niagara/') for path in evidence['niagara'])
    yield from wait(.23)
    shot('rupture')
    yield from wait(.87)
    shot('aftermath')
    yield from wait(1.2)
    shot('cleared')
    evidence['chain']=sorted(k for k,hp in damage().items() if hp==0)
    assert len(evidence['chain'])>=5
    assert bag.save_world()
    assert bag.load_world()
    yield from wait(.5)
    assert not shards() and not game.get_all_actors_of_class(w,u.RylraBlast)
    assert props['Drum_Gate_A'].is_broken() and trace(*ray)<0
    passed('Rifle fire ruptures the first drum, chains to a second and clears the barrier across save and reload')
    x=290+262.5*2.5+39
    yield from aim((x,-2235,100),(x,-2855,416))
    initial=trace((x,-2790,416),(x,-2900,416))
    assert 60<initial<70,('glass occluded before firing',initial)
    yield from shoot()
    assert props['Mill_2_N_Glass'].is_broken(),damage()
    assert not props['Mill_2_N_Lites'].is_broken()
    shot('glass')
    yield from measure('glass')
    assert trace((x,-2790,416),(x,-2900,416))<0,trace((x,-2790,416),(x,-2900,416))
    passed('Glazing separates into independently moving Chaos shards and leaves the steel casement standing')
    yield from wait(5.6)
    tap('Two')
    x=290+262.5*5.5
    yield from aim((x,-2657,104),(x,-2855,135))
    part=props['Mill_5_N_Skirt']
    opening=((x,-2770,135),(x,-2900,135))
    assert not part.is_broken() and trace(*opening)>0
    for i in range(3):yield from swing()
    assert not part.is_broken()
    tap('LeftMouseButton')
    yield from wait(.4)
    assert part.is_broken() and trace(*opening)<0,damage()
    shot('metal')
    yield from measure('mill_siding',8)
    assert not props['Mill_5_N_Lites'].is_broken() and not props['Mill_5_N_Glass'].is_broken()
    passed('Corrugated siding comes apart in eight rigid sections, opening a gap below an intact window')
    yield from wait(.6)
    # Use a real construction fixture with a roof resting on two independent
    # sections. The second foundation, its stairs and furniture must survive.
    tap('One')
    for item,n in [('Timber',158),('Scrap',120),('Components',30),('Stone',40),('Ingot',22),('Lock',1),('Breaker',1),('Lamp',1)]:
        bag.add_item(item,n)
    fixtures=build.run(p)
    wall,=pieces('Wall')
    wall_ray=lambda x:trace((x,-4550,153),(x,-4750,153))
    yield from aim((-2700,-4451,102),(-2700,-4650,148))
    assert wall_ray(-2700)>0
    assert not build_tool.demolish_building(pieces('Foundation')[0])
    wear=field.get_field_state().tool_wear
    shot('wall')
    yield from swing()
    assert field.get_field_state().tool_wear > wear
    assert wall.get_record().breach_mask==4,wall.get_record().breach_mask
    assert wall_ray(-2700)<0 and wall_ray(-2640)>0 and wall_ray(-2760)>0
    shot('firing-gap')
    before=count('Timber')
    assert field.repair_structure(wall,False)
    assert count('Timber')==before-1 and wall.get_record().breach_mask==0 and wall_ray(-2700)>0
    passed('A single hatchet contact cuts the aimed bay and one timber repairs the opening')
    for x in (-2700,-2640):
        yield from aim((x,-4451,105),(x,-4650,148))
        yield from swing()
    assert wall.get_record().breach_mask==12,wall.get_record().breach_mask
    assert wall_ray(-2700)<0 and wall_ray(-2640)<0
    assert bag.save_world() and bag.load_world()
    yield from wait(.6)
    wall,=pieces('Wall')
    assert wall.get_record().breach_mask==12 and wall_ray(-2700)<0
    yield from aim((-2670,-4453,108),(-2670,-4650,147))
    shot('breach')
    move=pawn.get_component_by_class(u.CharacterMovementComponent)
    move.set_movement_mode(u.MovementMode.MOVE_WALKING)
    p.set_control_rotation(u.Rotator(pitch=0,yaw=-90,roll=0))
    api.send_key(p,'W',True)
    for _ in range(100):
        if pawn.get_actor_location().y < -4730:break
        yield
    api.send_key(p,'W',False)
    assert pawn.get_actor_location().y < -4730,pawn.get_actor_location()
    passed('Two neighbouring bays stay open after reload and admit the walking player')
    tap('One')
    for x in (-2760,-2820,-2580):
        yield from aim((x,-4451,100),(x,-4650,148))
        yield from swing()
    assert not pieces('Wall') and len(pieces('Floor'))==1
    assert len(build.buildings(w))==8
    passed('A second support keeps the upper deck intact when a wall is lost')
    # A placed appliance on the deck follows it down when it loses its last support.
    yield from aim((-2680,-4902,444),(-2700,-4760,344))
    assert field.place_site('Lamp',V(-2700,-4760,342),0)
    assert sites('Lamp')[0].pose.translation.z>300
    yield from aim((-2700,-4444,100),(-2700,-4677,23))
    for _ in range(5):yield from swing()
    assert len(pieces('Foundation'))==1 and not pieces('Doorway') and not pieces('Door') and not pieces('Floor')
    assert len(pieces('Stairs'))==1 and len(build.buildings(w))==4
    assert sites('Lamp')[0].pose.translation.z < 25
    shot('collapse')
    passed('Loss of a footing collapses its frame, door and roof, drops the lamp and leaves independent stairs intact')
    # Fill a physical container with both item stacks and commercial cargo.
    yield from aim((-3300,-5003,102),(-3300,-4800,49))
    crate,=pieces('Storage')
    crate_id=crate.get_record().id
    economy=mode.capture_economy()
    economy.set_editor_property('Held',[2,0,0])
    mode.restore_economy(economy)
    assert mode.get_cargo_count()==2
    bag.transfer_storage(crate_id,True)
    assert bag.get_stored_cargo_count(crate_id)==2 and not mode.get_cargo_count()
    for item,n in [('Lock',1),('Ingot',2)]:assert bag.move_stack(crate_id,item,n,False)
    # Simulate reaching the broken crate with room for only one more trade good.
    economy.set_editor_property('Held',[11,0,0])
    mode.restore_economy(economy)
    timber=bag.get_stored_inventory(crate_id)['Timber']
    before=count('Timber')
    assert timber>0 and not before
    assert key_press('L') and crate.is_secured()
    assert field.repair_structure(crate,True)
    tap('Two')
    yield from wait(.7)
    for _ in range(10):yield from swing()
    assert not pieces('Storage')
    drop,=sites('Salvage')
    assert drop.contents['Timber']==timber and count('Timber')==before
    assert sum(drop.cargo)==2 and bag.is_storage_empty(crate_id)
    yield from wait(.4)
    assert field.use_site() and count('Timber')==timber and mode.get_cargo_count()==12
    assert sum(sites('Salvage')[0].cargo)==1
    assert bag.save_world() and bag.load_world()
    yield from wait(.45)
    assert sum(sites('Salvage')[0].cargo)==1 and count('Timber')==timber
    assert field.use_site() and count('Timber')==timber and mode.get_cargo_count()==12
    mode.restore_economy(economy)
    assert field.use_site() and not sites('Salvage') and mode.get_cargo_count()==12
    assert not field.use_site() and count('Timber')==timber
    passed('A locked reinforced crate spills its inventory once and excess cargo survives a full pack and reload')
    # The stair foundation's near edge is at -2550. Set the device on the
    # far side of the bench, outside the 620 cm shock radius of that edge.
    yield from aim((-1880,-5330,101),(-1880,-5170,19))
    assert field.place_site('Breaker',V(-1880,-5170,0),0)
    assert field.use_site() and sites('Breaker')[0].active
    yield from wait(.5)
    assert field.use_site() and not sites('Breaker')[0].active
    assert field.use_site() and sites('Breaker')[0].active
    yield from aim((-2660,-5980,108),(-2120,-5140,61),False)
    assert bag.save_world() and bag.load_world()
    yield from wait(.45)
    assert 0<sites('Breaker')[0].fuel<5
    yield from wait(5.1)
    assert not sites('Breaker') and not pieces('Workbench')
    passed('Pulse breaker arms, disarms, resumes its saved timer and takes out the workbench')
    yield from fell_tree()
    assert bag.save_world()
    remaining=damage()
    wanted={a.get_record().id.export_text() for a in build.buildings(w)}
    assert len(wanted)==2
    level.editor_request_end_play()
    while ed.get_game_world():yield
    for _ in range(12):yield
    assert api.begin_play_window(1600,900)
    yield from world()
    assert not shards() and damage()==remaining
    assert {a.get_record().id.export_text() for a in build.buildings(w)}==wanted
    assert not sites('Salvage') and not sites('Breaker') and trace(*ray)<0
    assert props['Gate_Slab'].is_broken() and props['Mill_2_N_Glass'].is_broken()
    assert props['Mill_5_N_Skirt'].is_broken() and trace(*opening)<0
    assert meadow_tree() and not meadow_tree().remaining_units
    passed('A fresh world restores the felled tree as depleted outside normal harvesting range')
    evidence['remaining_structures']=len(wanted)
    passed('Independent fresh world retains broken cover, remaining structures and consumed salvage')

def key_press(name):
    handled=api.send_key(p,name,True)
    api.send_key(p,name,False)
    return handled
def finish(status,error=None):
    report(status,error)
    u.log('Rylra destruction '+status+' '+str(error))
    level.editor_request_end_play()
    u.SystemLibrary.quit_editor()
def tick(dt):
    try:
        if time.monotonic()-started>425: raise TimeoutError(checks)
        next(steps)
        return True
    except StopIteration:finish('pass')
    except BaseException:finish('fail',traceback.format_exc())
    return False
report()
steps=run()
u.EditorPythonScripting.set_keep_python_script_alive(True)
handle=u.register_ticker_callback(tick,0)
