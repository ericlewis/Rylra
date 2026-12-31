"""Capture the native game viewport. No desktop screenshots or test-only render paths."""
import json, re, time, traceback
from pathlib import Path
import unreal as u
root=Path(u.Paths.project_dir()).resolve()
args=u.SystemLibrary.get_command_line()
slot=re.search(r'(?i)(?:^|\s)-OutlandsSaveSlot=(Rylra_Automation_[\w-]+)(?:\s|$)',args).group(1)
assert not u.GameplayStatics.does_save_game_exist(slot,0)
match=re.search(r'-RylraViews=([\w,]+)',args)
views=match[1].split(',') if match else ['spawn','pack','craft','chart','region','pause','forest','approach','aim','eyes','rain','night','stocked','workshop','hearth']
resolution=re.search(r'-RylraReviewSize=(\d+)x(\d+)',args)
size=tuple(map(int,resolution.groups())) if resolution else (1600,900)
out=root/'Saved/Review'/slot
out.mkdir(parents=True,exist_ok=True)
ed=u.get_editor_subsystem(u.UnrealEditorSubsystem)
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
api=u.OutlandsPlaytestLibrary
started=time.monotonic()
shots=[]
def key(p,name):
    api.send_key(p,name,True)
    api.send_key(p,name,False)
def wait(sec, frames=5):
    until=time.monotonic()+sec
    while time.monotonic()<until or frames>0:
        frames-=1
        yield
def capture(p,name):
    frames=root/'Saved'/'Reels'/slot
    frames.mkdir(parents=True,exist_ok=True)
    n=len(shots)
    assert api.record_game_view(p,slot,n)
    dest=out/(name+'.png')
    (frames/('%05d.png'%n)).rename(dest)
    shots.append(str(dest))
    u.log('Rylra view '+str(dest))
    pawn=p.get_controlled_pawn()
    camera=p.get_editor_property('player_camera_manager')
    u.log('Rylra camera %s eye=%s pawn=%s first=%s'%(name,camera.get_camera_location(),pawn.get_actor_location(),p.is_first_person()))

def run():
    assert level.load_level('/Game/Rylra/Maps/L_MeadowReach')
    assert api.begin_play_window(*size)
    while True:
        w=ed.get_game_world()
        p=u.GameplayStatics.get_player_controller(w,0) if w else None
        if isinstance(p,u.OutlandsPlayerController) and p.get_controlled_pawn():
            b=p.get_component_by_class(u.OutlandsSurvivalComponent)
            if b and b.is_world_ready():break
        yield
    assert b.get_save_slot()==slot
    mode=u.GameplayStatics.get_game_mode(w)
    actor=p.get_controlled_pawn()
    p.set_ignore_look_input(True)
    f=p.get_component_by_class(u.RylraFieldComponent)
    u.SystemLibrary.execute_console_command(w,'t.MaxFPS 60')
    if '-RylraHideHUD' in args:
        u.SystemLibrary.execute_console_command(w,'ShowHUD',p)
    if views[0]!='spawn':mode.set_time_of_day_hours(8.45)
    yield from wait(10,120)
    points={
        'arrival':((-3700,-2200,95),19,-4,8.45),
        'yard':((-2975,-1990,105),12,5,10.4),
        'coast':((1800,7030,218),49,-7,15.5),
        'dusk':((-3710,-2260,101),20,0,18.25),
        'night':((-3370,-1660,100),65,0,21.3),
        'forest':((-4900,-3480,120),-146,-4,9.3),
        'exchange':((-3200,-1520,100),90,1,10),
        'gate':((-1980,-2050,100),32,8,8.9),
        'rain':((-3700,-2200,101),19,0,12.2),
        'collector':((1800,8150,219),34,11,8.65),
        'grove':((-6090,-5030,102),-148,-5,10.55),
        'rail':((1650,7620,219),105,4,18.95),
        'home':((-3880,-5770,101),41,4,8.12),
        'west':((-1820,-2190,101),172,2,9.75),
        'plaza':((-2870,-2130,101),6,7,18.96),
        'orbital':((-3860,-4930,100),-18,11,17.3),
        'approach':((-3700,-2200,96),13,5.5,8.25),
        'afterglow':((-3700,-2200,96),13,5.5,19.55),
        'twilight':((-4030,-4360,98),35,6,19.55),
        'shift':((-3130,-2050,100),11,6,5.66),
        'canopy':((-7900,-5170,100),165,0,10.8),
        'wetland':((1800,8450,211),-72,1,16.25),
        'storm':((-3710,-2160,102),12,2,12.3),
        'lagoon':((1800,8400,211),67,2,8.75),
        'trailhead':((-3620,-3030,100),-92,1,6.12),
        'westpool':((11610,-33335,170),-61,3,7.58),
        'depotsunset':((11610,-33335,170),-61,3,19.7),
        'morning':((-3690,-2200,96),13.5,5,6.6),
        'mill':((-685,-2320,96),-19,9,8.86),
        'eaves':((745,-2100,102),-66,9,14.45),
        'crossing':((-3240,-1990,97),18,10,8.2),
        'armory':((-3530,-2410,99),10,4,16.3),
        'grovesun':((-5040,-3960,100),-134,-2,7.2),
        'lookout':((-5940,-5210,97),27,1,9.5),
        'homestead':((-3490,-5680,104),48,1,16.85),
        'hut':((-3320,-5790,106),62,1,8.35),
        'inside':((-2990,-4875,130),16,-5,8.2),
        'outdoor':((-2605,-5720,105),-112,-7,18.42),
    }
    loaded_pack=False
    for name in views:
        if p.is_first_person() != (name in ['eyes','rifle','borer','sight','reload','gaze','lower']):
            key(p,'P')
            yield from wait(.5,8)
        if name in ('sight','reload','gaze','lower'):
            key(p,'Three')
            p.set_control_rotation(u.Rotator(pitch={'gaze':36,'lower':-45}.get(name,-3),yaw=10,roll=0))
            yield from wait(1.17,25)
            if name=='sight':api.send_key(p,'RightMouseButton',True)
            if name=='reload':
                weapon=p.get_component_by_class(u.OutlandsWeaponComponent)
                weapon.restore_ammo(10,60)
                yield from wait(.3)
                key(p,'R')
            yield from wait(.70 if name=='reload' else 1.2,9)
            capture(p,name)
            if name=='sight':api.send_key(p,'RightMouseButton',False)
            if name=='reload':yield from wait(2.8,34)
            key(p,'One')
            p.set_control_rotation(u.Rotator(pitch=-3,yaw=10,roll=0))
            continue
        if name in ('stocked','workshop','campkit','filtered','crafting','stockednight','fullpack','stockedwoods'):
            # Scenic views freeze the capsule at a camera mark. Let the
            # feet settle on real terrain before capturing the live pose.
            movement=actor.get_component_by_class(u.CharacterMovementComponent)
            if not movement.is_moving_on_ground():
                movement.set_movement_mode(u.MovementMode.MOVE_WALKING)
                yield from wait(1.1,25)
                assert movement.is_moving_on_ground(),actor.get_actor_location()
            # Inspect overflow, condition and affordability with a known set of
            # materials in this disposable review slot. The unassisted walk has
            # its own entry point and never receives these supplies.
            if not loaded_pack:
                for item,n in [('Timber',246),('Stone',107),('Scrap',78),('Components',16),('Dressing',4),
                               ('Fiber',34),('Water',3),('Ration',3),('Fuel',3),('Ore',26),('Ingot',9),('Brine',8),
                               ('Catch',2),('Charcoal',13),('Lock',1),('Repair',2),('Seed',7),('Produce',2),
                               ('Meal',3),('Salts',3),('Coat',1),('Mask',1),('Plates',1)]:
                    b.add_item(item,n)
                for gear in ('Coat','Mask','Plates'):assert f.use_item(gear)
                loaded_pack=True
            if name=='fullpack':
                for item in ['Plates','Basket','Planter','Locker','Lamp','Still','Repeater','Receiver','Generator']:
                    b.add_item(item,1)
            mode.set_time_of_day_hours(19.87 if name=='stockednight' else 8.45)
            key(p,'Tab' if name in ('workshop','campkit','filtered','crafting') else 'I')
            yield from wait(.65,10)
            if name in ('campkit','crafting'):key(p,'Three')
            if name in ('stocked','stockedwoods'):key(p,'D')
            if name=='filtered':
                key(p,'Slash')
                for letter in 'GEN':key(p,letter)
            if name=='crafting':
                key(p,'Enter')
                yield from wait(.75,9)
                assert f.get_field_state().orders
            if name=='fullpack':
                for i in range(25):key(p,'Right')
            yield from wait(.9 if name=='crafting' else 2.4,8)
            assert f.is_open()
            capture(p,name)
            if name=='filtered':key(p,'Enter')
            if name=='crafting':key(p,'BackSpace')
            key(p,'Tab')
            yield from wait(.5,8)
            continue
        if name=='lowammo':
            weapon=p.get_component_by_class(u.OutlandsWeaponComponent)
            loaded=weapon.get_loaded_ammo()
            reserve=weapon.get_spare_ammo()
            key(p,'Three')
            weapon.restore_ammo(3,reserve)
            yield from wait(2,22)
            assert weapon.get_loaded_ammo()==3
            capture(p,name)
            weapon.restore_ammo(loaded,reserve)
            key(p,'One')
            continue
        if name in ('homestead','hut','inside','outdoor'):
            import sys
            sys.path.insert(0,str(root/'Tools/Rylra'))
            import validate_construction as build
            if not build.buildings(w):build.shelter(p)
            assert len(build.buildings(w))==16
        if name=='trade':
            actor.get_component_by_class(u.CharacterMovementComponent).disable_movement()
            actor.set_actor_location(u.Vector(-3190,-1190,118),False,True)
            p.set_control_rotation(u.Rotator(pitch=-7,yaw=90,roll=0))
            yield from wait(.5,8)
            p.interact()
            yield from wait(1.3,18)
            assert p.is_market_open()
            capture(p,name)
            p.close_context_panels()
            continue
        if name=='bearing':
            key(p,'M')
            key(p,'S')
            key(p,'M')
            yield from wait(1,18)
            capture(p,name)
            key(p,'M')
            key(p,'RightMouseButton')
            key(p,'M')
            continue
        if name=='pause':
            assert api.tap_viewport_key(p,'Escape')
            yield from wait(1,18)
            assert u.GameplayStatics.is_game_paused(w)
            capture(p,name)
            assert api.tap_viewport_key(p,'Escape')
            yield from wait(1,18)
            assert not u.GameplayStatics.is_game_paused(w)
            continue
        if name=='patrol':
            # A staged encounter for wardrobe review in the actual player viewport.
            director=mode.get_raider_director()
            director.set_patrols_paused(True)
            mode.set_time_of_day_hours(9.4)
            actor.get_component_by_class(u.CharacterMovementComponent).disable_movement()
            actor.set_actor_location(u.Vector(-3700,-2110,96),False,True)
            p.set_control_rotation(u.Rotator(pitch=-5,yaw=0,roll=0))
            assert director.spawn_patrol_near_player(1)==1
            yield from wait(2.5,30)
            rival=director.get_raider_pawn(0)
            assert rival
            rival.get_component_by_class(u.CharacterMovementComponent).disable_movement()
            rival.set_actor_location(u.Vector(-3400,-1985,94),False,True)
            rival.set_actor_rotation(u.Rotator(pitch=0,yaw=180,roll=0),True)
            key(p,'Three')
            yield from wait(1.8,32)
            api.send_key(p,'RightMouseButton',True)
            yield from wait(.7,15)
            capture(p,name)
            api.send_key(p,'RightMouseButton',False)
            director.set_threat_enabled(False)
            key(p,'One')
            continue
        if name in ('hearth','store','locker','shelter','threshold','reinforced','bench','stairwell','buildkit'):
            mode.set_time_of_day_hours(18.74)
            actor.get_component_by_class(u.CharacterMovementComponent).disable_movement()
            actor.set_actor_location(u.Vector(-3850,-5600,100),False,True)
            p.set_control_rotation(u.Rotator(pitch=-26,yaw=0,roll=0))
            if name=='hearth':
                b.add_item("Fire",1)
                b.add_item("Timber",7)
                assert f.place_site("Fire",u.Vector(-3630,-5600,0),0) and f.use_site()
                for item,loc in [('Planter',(-3650,-5410,0)),('Generator',(-3650,-5790,0))]:
                    b.add_item(item,1)
                    assert f.place_site(item,u.Vector(*loc),0), (item,loc)
            else:
                import sys
                sys.path.insert(0,str(root/'Tools/Rylra'))
                import validate_construction as build
                if not build.buildings(w):
                    for item,count in [('Timber',150), ('Scrap',80), ('Stone',50), ('Components',18), ('Fiber',10), ('Seed',4), ('Ingot',12)]:
                        b.add_item(item,count)
                    build.run(p)
                if name=='store':
                    build.move(actor,u.Vector(-3310,-5000,105))
                    p.set_control_rotation(u.Rotator(pitch=-18,yaw=90,roll=0))
                    p.interact()
                    assert p.is_storage_open()
                elif name=='locker':
                    p.close_context_panels()
                    build.move(actor,u.Vector(-3450,-5840,116))
                    p.set_control_rotation(u.Rotator(pitch=-4,yaw=46,roll=0))
                else:
                    # Same support, inventory, and hinge checks as the saved fixture.
                    mode.set_time_of_day_hours(8.78)
                    poses={
                        'shelter':((-2175,-5345,103),143,1),
                        'stairwell':((-3030,-5360,108),37,1),
                        'threshold':((-2270,-4820,100),176,2),
                        'reinforced':((-2270,-4820,100),176,2),
                        'bench':((-2090,-5310,100),90,-13),
                        'buildkit':((-3100,-5680,105),40,-25),
                    }
                    xyz,yaw,pitch=poses[name]
                    build.move(actor,u.Vector(*xyz))
                    p.set_control_rotation(u.Rotator(pitch=pitch,yaw=yaw,roll=0))
                    yield from wait(.6,8)
                    if name=='reinforced':
                        door=next(a for a in build.buildings(w) if a.get_record().piece==build.PIECES['Door'])
                        assert f.repair_structure(door,True)
                    if name=='bench':
                        p.interact()
                        assert p.is_workbench_open()
        if name in points:
            xyz,yaw,pitch,hour=points[name]
            mode.set_time_of_day_hours(hour)
            actor.get_component_by_class(u.CharacterMovementComponent).disable_movement()
            actor.set_actor_location(u.Vector(*xyz),False,True)
            p.set_control_rotation(u.Rotator(pitch=pitch,yaw=yaw,roll=0))
        menu={'craft':'Tab','chart':'M','region':'M','pack':'I','help':'H','build':'F','camp':'Tab','pick':'Two','equipment':'Three',
              'rifle':'Three','borer':'Two','aim':'Three','buildkit':'F'}.get(name)
        if menu:
            key(p,menu)
            if name=='camp':key(p,'Three')
            if name=='chart':key(p,'S')
            if name=='region':key(p,'SpaceBar')
            if name=='aim':api.send_key(p,'RightMouseButton',True)
        yield from wait(3 if menu else 6,30 if menu else 80)
        if name=='bench':assert p.is_workbench_open()
        if name=='store':assert p.is_storage_open()
        capture(p,name)
        if name=='aim':api.send_key(p,'RightMouseButton',False)
        if name=='chart':key(p,'RightMouseButton')
        if name in ('store','bench'):p.close_context_panels()
        if f.is_open():key(p,'Tab')
        elif menu in ['H','F']:
            key(p,menu)
            yield from wait(.2,4)
            if menu=='F':assert not p.get_component_by_class(u.OutlandsConstructionComponent).get_is_build_mode()
        elif menu in ['Two','Three']:key(p,'One')
    level.editor_request_end_play()
    while ed.get_game_world():yield
    yield from wait(1)
def tick(dt):
    try:
        if time.monotonic()-started>720:raise RuntimeError('Timed out')
        next(steps)
        return True
    except StopIteration:
        error=None
    except Exception:
        error=traceback.format_exc()
        u.log_error(error)
        level.editor_request_end_play()
    (out/'report.json').write_text(json.dumps(dict(shots=shots,error=error),indent=2))
    u.SystemLibrary.quit_editor()
    return False
u.EditorPythonScripting.set_keep_python_script_alive(True)
steps=run()
handle=u.register_ticker_callback(tick,0)
