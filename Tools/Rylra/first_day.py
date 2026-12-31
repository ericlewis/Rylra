"""A fresh intake-to-camp route. Drive the pawn with keys and camera turns only."""
import json
import math
from pathlib import Path
import re
import time
import traceback
import unreal as u

args = u.SystemLibrary.get_command_line()
match = re.search(r'(?:^|\s)-OutlandsSaveSlot=(Rylra_Automation_[\w-]+)(?:\s|$)', args)
assert match and not u.GameplayStatics.does_save_game_exist(match[1], 0)
slot = match[1]
folder = Path(u.Paths.project_dir()).resolve()/'Saved'/'Checks'/slot
folder.mkdir(parents=True, exist_ok=False)
timeline = []
editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
api = u.OutlandsPlaytestLibrary
started = time.monotonic()
recording = '-RylraFilm' in args
mix = '-DeterministicAudio' in args
frame = 0
rolling = False
last_game_time = None
if recording:
    assert '-UseFixedTimeStep' in args and '-fps=30' in args
    frames_dir = folder.parents[1]/'Reels'/slot
    frames_dir.mkdir(parents=True,exist_ok=False)
distance = 0
items = ('Timber','Stone','Scrap','Components','Fiber','Ore','Fire','Locker','Ration','Dressing','Water')

def report(error=None, status='running'):
    (folder/'route.json').write_text(json.dumps(dict(status=status,frames=frame,metres=round(distance*.01,2),
                                                  stops=timeline,error=error),indent=2))

def event(label):
    v = pawn.get_actor_location()
    data = dict(step=label, frame=frame, elapsed=round(u.GameplayStatics.get_time_seconds(world),2),
                metres=round(distance*.01,2), xyz_cm=[round(c) for c in (v.x,v.y,v.z)],
                pack={i:count(i) for i in items if count(i)})
    timeline.append(data)
    u.log('First day '+str(data))
    report()

def count(item):
    return bag.get_item_count(item)

def pos():
    v=pawn.get_actor_location()
    return v.x,v.y

def turn(yaw,pitch=-12):
    pc.set_control_rotation(u.Rotator(roll=0,pitch=pitch,yaw=yaw))

def pan(yaw,pitch=-12):
    start=pc.get_control_rotation()
    dy=(yaw-start.yaw+180)%360-180
    dp=(pitch-start.pitch+180)%360-180
    steps=max(8,round(math.hypot(dy,dp)*.22))
    for i in range(1,steps+1):
        t=i/steps
        t=t*t*(3-2*t)
        turn(start.yaw+t*dy,start.pitch+t*dp)
        yield

def hold(key,down):
    api.send_key(pc,key,down)

def wait(seconds):
    end=u.GameplayStatics.get_time_seconds(world)+seconds
    while u.GameplayStatics.get_time_seconds(world)<end: yield

def press(key):
    hold(key,True)
    yield
    hold(key,False)
    yield from wait(.11)

def walk(x,y,stop=54):
    """Steer toward a point. Steering cannot change elevation, speed or collision."""
    global distance
    previous=pos()
    best=math.dist(previous,(x,y))
    blocked=0
    u.log('First day walk '+str((round(x),round(y),stop)))
    if best<=stop:return
    yield from pan(math.degrees(math.atan2(y-previous[1],x-previous[0])))
    hold('W',True)
    try:
        while math.dist(pos(),(x,y))>stop:
            px,py=pos()
            turn(math.degrees(math.atan2(y-py,x-px)))
            yield
            here=pos()
            step=math.dist(previous,here)
            assert step<80 and pawn==pc.get_controlled_pawn(), ('Discontinuous travel',previous,here)
            distance+=step
            previous=here
            left=math.dist(here,(x,y))
            if left<best-3:
                best,blocked=left,0
            else:
                blocked+=1
            if blocked==11:hold('SpaceBar',True)
            if blocked>=12:hold('SpaceBar',False)
            assert blocked<68, ('Stuck walking',here,(x,y),best)
    finally:
        hold('W',False)
        hold('SpaceBar',False)
    yield from wait(.36)

def nearest(kind):
    nodes=[]
    for a in u.GameplayStatics.get_all_actors_of_class(world,u.OutlandsResourceSite):
        if str(a.resource_type)!=kind or a.remaining_units<=0:continue
        cap=a.get_component_by_class(u.CapsuleComponent)
        center=cap.get_world_location() if cap and str(a.get_required_tool())!='None' else a.get_actor_location()
        nodes.append((math.dist(pos(),(center.x,center.y)),a,cap,center))
    return min(nodes,key=lambda row:row[0])

def harvest(kind,minimum):
    _,node,cap,center=nearest(kind)
    tool=str(node.get_required_tool())
    u.log('First day target '+str((kind,str(node.get_name()),center,tool,node.remaining_units)))
    if tool=='None':
        yield from walk(center.x,center.y,255)
        assert pc.get_nearby_site()==node
        yield from press('E')
    else:
        yield from press('One' if tool=='Axe' else 'Two')
        radius=cap.get_scaled_capsule_radius()
        yield from walk(center.x,center.y,radius+180)
        for dz in (20,-10,-42,44):
            aim=u.Vector(center.x,center.y,pawn.get_actor_location().z+dz)
            for _ in range(6):
                camera=pc.get_editor_property('player_camera_manager').get_camera_location()
                view=u.MathLibrary.find_look_at_rotation(camera,aim)
                current=pc.get_control_rotation()
                if max(abs((view.yaw-current.yaw+180)%360-180),abs((view.pitch-current.pitch+180)%360-180))<.6:break
                yield from pan(view.yaw,view.pitch)
            yield from wait(.14)
            if tools.get_target_node()==node:break
        assert tools.get_target_node()==node, ('No clear reach',pos(),kind,center,radius)
        hold('LeftMouseButton',True)
        for _ in range(135):
            if count(kind)>=minimum:break
            yield
        hold('LeftMouseButton',False)
        yield from wait(.75)
    assert count(kind)>=minimum, (kind,count(kind))
    event('Gather '+kind)

def deploy(item,row,heading):
    yield from pan(heading,-25)
    yield from press('Tab')
    assert field.is_open()
    yield from press('Three')
    for _ in range(row):yield from press('Down')
    yield from press('Enter')
    orders=field.get_field_state().orders
    assert orders and str(orders[0].recipe)==item, (item,orders)
    for _ in range(270):
        if count(item):break
        yield
    assert count(item)==1
    event('Craft '+item)
    yield from press('Enter')
    assert field.is_placing()
    yield from pan(heading,-22)
    yield from wait(.65)
    yield from press('Enter')
    assert not field.is_placing() and count(item)==0, (item,'place',pos())
    yield from press('E')
    state=field.get_field_state()
    site=next(x for x in state.sites if str(x.kind)==item)
    if item=='Fire':assert site.fuel>0
    if item=='Locker':
        home=state.home.export_text()
        assert home==site.id.export_text() and home!=u.Guid().export_text(), (home,site.id.export_text())
    event('Stoke hearth' if item=='Fire' else 'Claim camp locker')
    yield from wait(1.4)

def route():
    global world,pc,bag,field,tools,pawn,rolling
    assert level.load_level('/Game/Rylra/Maps/L_MeadowReach')
    assert api.begin_play_window(1600,900)
    while True:
        world=editor.get_game_world()
        pc=u.GameplayStatics.get_player_controller(world,0) if world else None
        if isinstance(pc,u.OutlandsPlayerController) and pc.get_controlled_pawn():
            bag=pc.get_component_by_class(u.OutlandsSurvivalComponent)
            if bag and bag.is_world_ready():break
        yield
    pawn=pc.get_controlled_pawn()
    pc.set_ignore_look_input(True)
    # PIE normally pauses world ticks while Slate prioritizes window resizing.
    # Offline audio continues per engine tick. Keep their clocks in step here.
    u.SystemLibrary.execute_console_command(world,'Slate.bAllowThrottling 0')
    field=pc.get_component_by_class(u.RylraFieldComponent)
    tools=pc.get_component_by_class(u.OutlandsHarvestComponent)
    construction=pc.get_component_by_class(u.OutlandsConstructionComponent)
    assert bag.get_save_slot()==slot
    assert not pc.is_first_person()
    assert sum(count(i) for i in items[:8])==0
    yield from wait(4)
    if mix:
        u.AudioMixerLibrary.start_recording_output(world,120.)
    rolling=recording
    event('Wake at the intake')
    yield from wait(1.15)
    for item in ('Timber','Stone','Scrap','Components'):
        d,a,c,v=nearest(item)
        u.log('First day nearby '+str((item,v,str(a.get_required_tool()),round(d))))
    yield from walk(-1320,-1880)
    assert isinstance(pc.get_nearby_site(),u.OutlandsLootSite),pc.get_nearby_site()
    yield from pan(38,-27)
    yield from press('E')
    assert count('Components')>=1 and count('Scrap')>=5
    event('Search a yard cache')
    yield from harvest('Scrap',7)
    yield from walk(-3490,-2190)
    yield from harvest('Timber',18)
    yield from press('M')
    yield from press('S')
    assert field.get_waypoint_distance()>0
    event('Mark stone on the chart')
    yield from wait(1.5)
    yield from press('M')
    yield from walk(-3720,-2880)
    yield from walk(-3686,-4370)
    yield from harvest('Stone',8)
    yield from press('M')
    yield from press('RightMouseButton')
    assert field.get_waypoint_distance()<0
    yield from press('M')
    yield from walk(-3840,-5360)
    event('Reach the meadow')
    yield from deploy('Fire',0,0)
    yield from deploy('Locker',3,-90)
    yield from pan(90,-29)
    yield from press('F')
    yield from press('One')
    yield from wait(.8)
    # Look for a free neighbouring cell, including alternatives if a trader
    # occupies the eastern footprint. Use exactly the preview a player sees.
    for yaw,pitch in ((47,-25),(132,-21),(-138,-21),(-24,-17),(8,-19)):
        if construction.is_preview_placeable():break
        u.log('First day preview: '+construction.get_status_text())
        yield from pan(yaw,pitch)
        yield from wait(.45)
    assert construction.is_preview_placeable(), construction.get_status_text()
    timber=count('Timber')
    yield from press('Enter')
    assert count('Timber')==timber-8, construction.get_status_text()
    yield from press('F')
    event('Place a foundation')
    yield from wait(.7)
    yield from pan(-24,-24)
    yield from press('F5')
    assert u.GameplayStatics.does_save_game_exist(slot,0)
    state=field.get_field_state()
    assert state.deaths==0 and len(state.sites)==2
    event('Save living camp')
    yield from wait(2.)
    rolling=False
    if mix:
        u.AudioMixerLibrary.stop_recording_output(world,u.AudioRecordingExportType.WAV_FILE,slot,'')
        bounced=folder.parents[1]/'BouncedWavFiles'/(slot+'.wav')
        for _ in range(120):
            if bounced.exists() and bounced.stat().st_size>48000: break
            yield
        assert bounced.exists() and bounced.stat().st_size>48000, bounced
        yield from wait(.5)
    saved={item:count(item) for item in items}
    home=state.home.export_text()
    level.editor_request_end_play()
    while editor.get_game_world():yield
    for _ in range(14):yield
    level.editor_request_begin_play()
    while True:
        world=editor.get_game_world()
        pc=u.GameplayStatics.get_player_controller(world,0) if world else None
        if isinstance(pc,u.OutlandsPlayerController) and pc.get_controlled_pawn():
            bag=pc.get_component_by_class(u.OutlandsSurvivalComponent)
            if bag and bag.is_world_ready():break
        yield
    yield from wait(1)
    assert bag.get_save_slot()==slot and saved=={item:count(item) for item in items}
    restored=pc.get_component_by_class(u.RylraFieldComponent).get_field_state()
    assert len(restored.sites)==2 and restored.home.export_text()==home
    assert any(str(site.kind)=='Fire' and site.fuel>0 for site in restored.sites)
    foundations=[a for a in u.GameplayStatics.get_all_actors_of_class(world,u.OutlandsBuilding)
                 if not a.is_preview() and a.get_record().piece==u.OutlandsBuildPiece.FOUNDATION]
    assert len(foundations)==1
    u.log('First day reloaded the pack, foundation, lit hearth and claimed locker.')
    level.editor_request_end_play()
    while editor.get_game_world():yield

def tick(dt):
    global frame,last_game_time
    try:
        if time.monotonic()-started>(900 if recording else 300): raise TimeoutError(timeline[-1:])
        # Slate can run multiple ticker callbacks between actual gameplay frames
        # during texture pool rebuilds and window changes. Advance input and audio-
        # synchronized video only once per simulated frame.
        live=editor.get_game_world()
        current=u.GameplayStatics.get_time_seconds(live) if live else None
        if current and current==last_game_time:return True
        last_game_time=current
        next(run)
        if rolling:
            assert api.record_game_view(pc,slot,frame), frame
            frame+=1
        return True
    except StopIteration:
        report(status='pass')
    except Exception:
        error=traceback.format_exc()
        u.log_error(error)
        report(error,'fail')
        level.editor_request_end_play()
    u.SystemLibrary.quit_editor()
    return False

u.EditorPythonScripting.set_keep_python_script_alive(True)
run=route()
handle=u.register_ticker_callback(tick,0)
