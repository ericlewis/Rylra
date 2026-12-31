"""Record a deterministic sequence of gameplay views, using only a fresh PIE slot.

Input drives walking, gathering, crafting and interaction. Shot changes reposition
the pawn between locations. The shelter and a single pulse breaker are staged
after gathering. Changing the time of day gives repeatable exposure and weather.
"""
from pathlib import Path
import json, re, sys, time, traceback
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
sys.path.insert(0,str(root/'Tools/Rylra'))
from approach import tool_nodes, approach_node, aim_from_camera
import validate_construction as build
args=u.SystemLibrary.get_command_line()
slot=re.search(r'(?i)(?:^|\s)-OutlandsSaveSlot=(Rylra_Automation_[\w-]+)(?:\s|$)',args).group(1)
assert not u.GameplayStatics.does_save_game_exist(slot,0)
out=root/'Saved/Reels'/slot
out.mkdir(parents=True,exist_ok=False)
ed=u.get_editor_subsystem(u.UnrealEditorSubsystem)
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
api=u.OutlandsPlaytestLibrary
V=u.Vector
started=time.monotonic()
scenes=[]
number=0
mix='-DeterministicAudio' in args
mix_start=None
last_tick=None
def pause(frames):
    for _ in range(frames): yield
def shot(label,frames,animate=None):
    global number
    u.log('Rylra film ' + label)
    row={'label':label, 'frame':number, 'time':u.GameplayStatics.get_time_seconds(w)}
    scenes.append(row)
    for i in range(frames):
        if animate:animate(i/max(1,frames-1))
        assert api.record_game_view(p,slot,number), (label,number)
        number+=1
        yield
    row['duration']=u.GameplayStatics.get_time_seconds(w)-row['time']
    (out/'shots.json').write_text(json.dumps(scenes,indent=2))
def turn(yaw,pitch):
    p.set_control_rotation(u.Rotator(roll=0,pitch=pitch,yaw=yaw))
def key(name):
    api.send_key(p,name,True)
    api.send_key(p,name,False)
def move(xyz,yaw,pitch):
    build.move(avatar,V(*xyz))
    turn(yaw,pitch)
def aim(item,tool):
    h=p.get_component_by_class(u.OutlandsHarvestComponent)
    nodes=tool_nodes(w,item,tool,avatar)
    for i in range(min(len(nodes)*4,24)):
        node,point=approach_node(p,avatar,nodes,i)
        yield from pause(8)
        for _ in range(1 if p.is_first_person() else 6):
            aim_from_camera(p,point)
            yield from pause(5)
        if h.get_target_node()==node:return
    raise RuntimeError('No visible node '+item)

def point_at(point):
    for _ in range(5):
        aim_from_camera(p,point)
        yield from pause(3)

def breach():
    # Front-on tool contact. No damage helpers or edits to the saved record.
    wall=next(a for a in build.buildings(w) if a.get_record().piece==build.PIECES['Wall']
              and (a.get_actor_location()-V(-3000,-4650,30)).length()<3)
    move((-3000,-4451,104),-90,-5)
    key('P')
    yield from pause(32)
    for i,x in enumerate((-3000,-2940)):
        yield from point_at(V(x,-4650,156))
        if not i:yield from shot('Find a weak point',21)
        key('LeftMouseButton')
        yield from shot('Cut an opening' if i==0 else 'Widen the breach',32)
        mask=wall.get_record().breach_mask
        # This wall faces 180 degrees. Moving east from the centre removes
        # local bay 1, and must clear collision at the aimed world position.
        assert mask==(4 if i==0 else 6),mask
        assert api.trace_distance(p,V(x,-4550,156),V(x,-4750,156),[avatar])<0
        scenes[-1]['missing_bays']=mask.bit_count()
    yield from shot('Broken cover',32)
    key('P')

def mill_breaker(bag,field):
    # One supplied device. The five-second countdown, retreat and collapse
    # play continuously at normal game speed from the interaction onward.
    x=1733.75
    move((x,-2530,102),-81,-29)
    # The construction fixture freezes its pawn for precise part placement.
    avatar.get_component_by_class(u.CharacterMovementComponent).set_movement_mode(u.MovementMode.MOVE_WALKING)
    bag.add_item('Breaker',1)
    yield from pause(45)
    assert field.place_site('Breaker',V(x,-2700,0),0)
    yield from pause(59)
    yield from shot('Pulse breaker',23)
    key('E')
    yield from shot('Arm the breaker',14)
    assert any(str(s.kind)=='Breaker' and s.active for s in field.get_field_state().sites)
    backing=True
    def retreat(t):
        nonlocal backing
        if avatar.get_actor_location().y>=-1860 and backing:
            api.send_key(p,'S',False)
            backing=False
        alpha=min(1.,t*1.9)
        alpha=alpha*alpha*(3.-2.*alpha)
        turn(-81,-29+30*alpha)
    api.send_key(p,'S',True)
    try:
        yield from shot('Clear the mill wall',102,retreat)
    finally:
        if backing:api.send_key(p,'S',False)
    retreat_cm=(avatar.get_actor_location()-V(x,-2530,102)).length()
    assert avatar.get_actor_location().y>-1990,avatar.get_actor_location()
    scenes[-1]['retreat_cm']=round(retreat_cm,1)
    yield from shot('Open the pump hall',142)
    parts={str(k) for k,v in field.get_field_state().environment.items() if v==0}
    assert {'Mill_5_N_Skirt','Mill_5_N_Glass'}.issubset(parts),parts
    scenes[-1]['broken_mill_parts']=sorted(k for k in parts if k.startswith('Mill_'))

def rupture():
    # The visible storage tanks, materials and collision are part of the map.
    # Fire the equipped weapon and leave the simulation to resolve the blast.
    parts={str(a.get_editor_property('piece_id')):a for a in u.GameplayStatics.get_all_actors_of_class(w,u.RylraBreakable)}
    assert not parts['Drum_Gate_A'].is_broken() and not parts['Gate_Slab'].is_broken()
    move((-2865,-2345,103),86,-5)
    key('Three')
    yield from pause(53)
    api.send_key(p,'RightMouseButton',True)
    yield from pause(23)
    target=V(-2820,-1572,52)
    yield from point_at(target)
    yield from shot('Fuel drums',24)
    gun=p.get_component_by_class(u.OutlandsWeaponComponent)
    before=gun.get_loaded_ammo()
    def triggers(alpha):
        tick=round(alpha*145)
        if tick in (0,15,30,45,60) and not parts['Drum_Gate_A'].is_broken():
            aim_from_camera(p,target)
            api.send_key(p,'LeftMouseButton',True)
        if tick in (2,17,32,47,62):api.send_key(p,'LeftMouseButton',False)
        if tick==84:api.send_key(p,'RightMouseButton',False)
    yield from shot('Chain reaction',146,triggers)
    assert parts['Drum_Gate_A'].is_broken() and parts['Drum_Gate_B'].is_broken() and parts['Gate_Slab'].is_broken()
    scenes[-1]['rounds']=before-gun.get_loaded_ammo()
    assert scenes[-1]['rounds']>0
    scenes[-1]['destroyed']=sum(a.is_broken() for a in parts.values())
    yield from shot('Cleared barrier',72)
    key('One')

def shoot():
    global w,p,avatar,mix_start
    assert level.load_level('/Game/Rylra/Maps/L_MeadowReach')
    assert api.begin_play_window(1600,900)
    while True:
        w=ed.get_game_world()
        p=u.GameplayStatics.get_player_controller(w,0) if w else None
        if isinstance(p,u.OutlandsPlayerController) and p.get_controlled_pawn():
            b=p.get_component_by_class(u.OutlandsSurvivalComponent)
            if b and b.is_world_ready():break
        yield
    assert b.get_save_slot()==slot
    mode=u.GameplayStatics.get_game_mode(w)
    avatar=p.get_controlled_pawn()
    f=p.get_component_by_class(u.RylraFieldComponent)
    p.set_ignore_look_input(True)
    u.SystemLibrary.execute_console_command(w,'Slate.bAllowThrottling 0')
    mode.set_time_of_day_hours(7.32)
    turn(13,1)
    yield from pause(185)
    if mix:
        u.AudioMixerLibrary.start_recording_output(w,90.)
        mix_start=u.GameplayStatics.get_time_seconds(w)
    begin=avatar.get_actor_location()
    api.send_key(p,'W',True)
    yield from shot('Intake road',96,lambda a:turn(13-10*a,1+3*a))
    api.send_key(p,'W',False)
    delta=(avatar.get_actor_location()-begin).length()
    u.log('Rylra walked %.1f cm'%delta)
    scenes[-1]['walk_cm']=delta
    yield from pause(20)
    mode.set_time_of_day_hours(9.2)
    move((-4900,-3480,108),-169,-4)
    yield from pause(80)
    yield from shot('Meadow forest',88,lambda a:turn(-169+30*a,-4+10*a))
    for item,tool,keyname in [('Timber','Axe','One'),('Stone','Pickaxe','Two')]:
        if item=='Stone':key('P')
        key(keyname)
        yield from aim(item,tool)
        before=b.get_item_count(item)
        yield from pause(20)
        yield from shot('Find '+item,12)
        api.send_key(p,'LeftMouseButton',True)
        yield from shot('Harvest '+item,55)
        api.send_key(p,'LeftMouseButton',False)
        yield from shot('Collect '+item,19)
        assert b.get_item_count(item)>before
        scenes[-1]['yield']=b.get_item_count(item)-before
    key('P')
    key('One')
    move((-3850,-5600,100),0,-16)
    mode.set_time_of_day_hours(17.9)
    yield from pause(40)
    key('Tab'); key('Three')
    yield from shot('Choose stone hearth',28)
    key('Enter')
    assert f.get_field_state().orders
    yield from shot('Craft from gathered supplies',48)
    for _ in range(200):
        if b.get_item_count('Fire'):break
        yield
    assert b.get_item_count('Fire')==1
    key('Enter')
    assert f.is_placing()
    turn(0,-31)
    yield from shot('Place the hearth',23)
    key('Enter')
    assert not f.is_placing()
    yield from pause(5)
    key('E')
    yield from pause(15)
    assert any(s.fuel>0 for s in f.get_field_state().sites if str(s.kind)=='Fire')
    yield from shot('Stoke fire',69,lambda a:turn(-3+6*a,-30+2*a))
    build.shelter(p)
    move((-3440,-5790,108),45,0)
    mode.set_time_of_day_hours(16.6)
    yield from pause(76)
    yield from shot('Shelter and landing',78,lambda a:turn(45+18*a,1-4*a))
    key('F')
    yield from pause(12)
    key('One')
    yield from shot('Construction',46,lambda a:turn(63-17*a,-25+3*a))
    key('F')
    yield from pause(24)
    yield from breach()
    move((-3700,-2200,105),18,3)
    mode.set_time_of_day_hours(12.18)
    yield from pause(135)
    yield from shot('Rain over the pump house',79,lambda a:turn(18-22*a,3-2*a))
    mode.set_time_of_day_hours(9.9)
    yield from mill_breaker(b,f)
    move((11610,-33335,170),-61,0)
    mode.set_time_of_day_hours(9.4)
    yield from pause(130)
    yield from shot('West Pool depot',72,lambda a:turn(-61+14*a,-4+6*a))
    mode.set_time_of_day_hours(16.7)
    yield from rupture()
    move((-3700,-2200,96),11,0)
    mode.set_time_of_day_hours(18.72)
    key('Three')
    yield from pause(50)
    yield from shot('Field rifle',25)
    api.send_key(p,'RightMouseButton',True)
    yield from shot('Shoulder view',55,lambda a:turn(11+6*a,a))
    api.send_key(p,'RightMouseButton',False)
    key('One')
    move((-3120,-1700,107),110,-3)
    mode.set_time_of_day_hours(20.45)
    yield from pause(90)
    yield from shot('Evening market',76,lambda a:turn(110-20*a,-3+2*a))
    move((-4030,-4360,98),40,3)
    mode.set_time_of_day_hours(19.55)
    yield from pause(90)
    yield from shot('The timber trail',84,lambda a:turn(40-16*a,3+6*a))
    if mix:
        u.AudioMixerLibrary.stop_recording_output(w,u.AudioRecordingExportType.WAV_FILE,slot,'')
        wav=root/'Saved/BouncedWavFiles'/(slot+'.wav')
        for _ in range(150):
            if wav.is_file() and wav.stat().st_size>48000:break
            yield
        assert wav.is_file() and wav.stat().st_size>48000
    yield from pause(10)
    assert len(list(out.glob('*.png')))==number
    level.editor_request_end_play()
    while ed.get_game_world():yield
    yield from pause(8)

def tick(dt):
    global last_tick
    try:
        if time.monotonic()-started>900:raise RuntimeError("Capture timeout")
        live=ed.get_game_world()
        now=u.GameplayStatics.get_time_seconds(live) if live else None
        if now and now==last_tick:return True
        last_tick=now
        next(frames)
        return True
    except StopIteration:
        error=None
    except Exception:
        error=traceback.format_exc()
        u.log_error(error)
        level.editor_request_end_play()
    (out/'result.json').write_text(json.dumps({'frames':number,'error':error,'mix_start':mix_start},indent=2))
    u.SystemLibrary.quit_editor()
    return False
u.EditorPythonScripting.set_keep_python_script_alive(True)
frames=shoot()
handle=u.register_ticker_callback(tick,0)
