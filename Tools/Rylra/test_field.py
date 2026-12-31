"""UE 5.9 PIE. Requires a disposable, previously unused Rylra_Automation_ slot."""
import json
import re
import sys
import time
import traceback
from pathlib import Path
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
sys.path.insert(0,str(root/'Tools/Rylra'))
import validate_construction as build
from approach import tool_nodes, approach_node, aim_from_camera, ground_z

args=u.SystemLibrary.get_command_line()
slot=re.search(r'(?i)(?:^|\s)-OutlandsSaveSlot=(Rylra_Automation_[\w-]+)(?:\s|$)',args).group(1)
assert not u.GameplayStatics.does_save_game_exist(slot,0), "Use an unused test slot"
report=root / "Saved" / (slot + ".json")
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
editor=u.get_editor_subsystem(u.UnrealEditorSubsystem)
api=u.OutlandsPlaytestLibrary
V=u.Vector
checks=[]
start=time.monotonic()
def record(status='running', error=None):
    report.write_text(json.dumps(dict(status=status, checks=checks, error=error), indent=2))
def passed(label):
    checks.append(label)
    u.log('Rylra pass: '+label)
    record()
def all_of(w,cls):
    return list(u.GameplayStatics.get_all_actors_of_class(w,cls))
def key(p,name):
    result=api.send_key(p,name,True)
    api.send_key(p,name,False)
    return result
def click_pack(p,x,y):
    # Coordinates in the 1500 x 850 equipment composition, before letterboxing.
    width,height=p.get_viewport_size()
    scale=min(width/1500,height/850)
    return api.click_game_view(p,.5+(x-750)*scale/width,.5+(y-425)*scale/height)
def menu_button(p,caption):
    # Common UI keeps hidden sections alive. Ignore buttons in those sections.
    for button in u.ObjectIterator(u.Button):
        if button.get_world()!=p.get_world():continue
        label=button.get_content()
        if not isinstance(label,u.TextBlock) or not str(label.get_text()).startswith(caption):continue
        parent=button
        while parent and parent.is_rendered():parent=parent.get_parent()
        if not parent:return button
    return None
def await_world():
    while True:
        w=editor.get_game_world()
        p=u.GameplayStatics.get_player_controller(w,0) if w else None
        if p and isinstance(p,u.OutlandsPlayerController) and p.get_controlled_pawn():
            bag=p.get_component_by_class(u.OutlandsSurvivalComponent)
            if bag and bag.is_world_ready():
                assert bag.get_save_slot()==slot
                # Each PIE restart creates a new controller. Keep both runs
                # isolated from physical pointer movement during timed checks.
                p.set_ignore_look_input(True)
                return w,p,bag,p.get_component_by_class(u.RylraFieldComponent),p.get_controlled_pawn()
        yield
def wait(w,seconds):
    end=u.GameplayStatics.get_time_seconds(w)+seconds
    while u.GameplayStatics.get_time_seconds(w)<end: yield

def gather(w,p,avatar,b,key_name,item,tool):
    h=p.get_component_by_class(u.OutlandsHarvestComponent)
    nodes=tool_nodes(w,item,tool,avatar)
    assert nodes
    assert key(p,key_name)
    for attempt in range(min(len(nodes)*4,20)):
        node,aim=approach_node(p,avatar,nodes,attempt)
        yield from wait(w,.23)
        # Turning also moves the shoulder camera. Converge on the trunk from the
        # actual eye after each turn instead of hitting the edge of its capsule.
        for _ in range(1 if p.is_first_person() else 6):
            aim_from_camera(p,aim)
            yield from wait(w,.12)
        if h.get_target_node()==node:break
    else:raise ValueError("No clear line to "+item)
    before=b.get_item_count(item)
    units=node.remaining_units
    if item=='Stone':
        assert key(p,'One') and key(p,'LeftMouseButton')
        yield from wait(w,1)
        assert node.remaining_units==units and b.get_item_count(item)==before
        assert key(p,key_name)
        passed("Wrong tool leaves the deposit and bag unchanged")
    assert key(p,'LeftMouseButton') and h.is_swinging()
    assert b.get_item_count(item)==before
    yield from wait(w,1)
    gained=b.get_item_count(item)-before
    assert gained>0 and gained==units-node.remaining_units,(item,gained,units,node.remaining_units)
    passed(("First-person " if p.is_first_person() else "Third-person ")+item+" harvest paid only on contact")

def assert_uniform(avatar):
    wearers=[a for a in all_of(avatar,u.RylraOperator) if a.get_parent_actor()==avatar]
    assert len(wearers)==1,wearers
    mesh=wearers[0].get_component_by_class(u.SkeletalMeshComponent)
    assert mesh.get_skeletal_mesh_asset().get_name()=='SK_SOF_A_ue5'
    assert mesh.get_editor_property('leader_pose_component')==avatar.get_component_by_class(u.SkeletalMeshComponent)
    hand=mesh.get_socket_transform('hand_r',u.RelativeTransformSpace.RTS_COMPONENT).translation
    assert (hand-V(-47.768,15.699,104.466)).length()>4,('Uniform stuck in reference pose',hand)
    return wearers[0]

def gauge(component):
    value=component.get_material(component.get_material_index('Salt_reserve'))
    assert isinstance(value,u.MaterialInstanceDynamic),value
    return value.get_scalar_parameter_value('Reserve')

def forest_resources(w,p,avatar,b):
    # Two locations outside the authored resource sites, from the MAWI instance survey.
    def field_sites():
        return [a for a in all_of(w,u.OutlandsResourceSite) if a.get_name().startswith('MF_')]
    for x,y,kind in [(-9020,-3098,'Timber'),(-22231,18477,'Stone')]:
        build.move(avatar,V(x-280,y,ground_z(p,x-280,y)+100))
        yield from wait(w,.75)
        nearby=[a for a in field_sites() if str(a.resource_type)==kind and
                (a.get_actor_location()-V(x,y,a.get_actor_location().z)).length()<3]
        assert len(nearby)==1,(x,y,kind,[a.get_name() for a in field_sites()][:10])
        node=nearby[0]
        assert node.get_component_by_class(u.StaticMeshComponent).static_mesh.get_path_name().startswith('/Game/MWMeadowForest/')
        assert node.hit_with_tool('Pickaxe' if kind=='Timber' else 'Axe')==0
        assert node.hit_with_tool(node.get_required_tool())>0
        assert node.get_hits_remaining()==3
    count=len(field_sites())
    assert b.save_world()
    assert node.hit_with_tool('Pickaxe')>0 and node.get_hits_remaining()==2
    assert b.load_world()
    assert node.get_hits_remaining()==3 and len(field_sites())==count
    passed("MAWI trees and rocks become finite deposits in reach and preserve partial yields on load")

def verify_terrain(w,p):
    meadow,=all_of(w,u.RylraMeadow)
    landscape,=all_of(w,u.Landscape)
    assert len(landscape.get_components_by_class(u.LandscapeComponent))==256
    assert any(a.get_actor_label()=='SM_MW_Water' and abs(a.get_actor_location().z+190)<1 for a in all_of(w,u.StaticMeshActor))
    for x,y in [(-3700,-2200),(-3840,-5400),(-8890,-5244),(1800,7500),(33000,21900),(-55600,-24200)]:
        terrain_z=ground_z(p,x,y)
        map_z=meadow.surface_at(V(x,y,0))
        assert abs(terrain_z-map_z)<3,(x,y,terrain_z,map_z)
    assert abs(meadow.surface_at(V(-3700,-2200,0)))<1 and meadow.surface_at(V(1800,8500,0))<-190
    shore=meadow.nearest_water(V(1800,7530,0))
    assert abs(meadow.surface_at(shore)+190)<1 and (shore-V(1800,7530,-190)).length()<590
    passed("MAWI landscape collision, survey, pier bank and water surface agree in station coordinates")

def run():
    assert level.load_level('/Game/Rylra/Maps/L_MeadowReach')
    assert api.begin_play_window(1600,900)
    w,p,b,f,avatar=yield from await_world()
    u.SystemLibrary.execute_console_command(w,'Slate.bAllowThrottling 0')
    yield from wait(w,1.5)
    mode=u.GameplayStatics.get_game_mode(w)
    assert f and b.get_item_count('Timber')==0 and b.get_item_count('Stone')==0
    assert len(all_of(w,u.OutlandsResourceSite))>=95
    assert len([d for d in all_of(w,u.OutlandsTraderSite) if d.get_dealer_character()])==3
    passed("Meadow Reach, fresh pack, at least 95 resource sites and three assembled traders")
    verify_terrain(w,p)
    wearer=assert_uniform(avatar)
    carry=next(c for c in wearer.get_components_by_class(u.RylraWeaponVisual) if c.get_name()=='PackRifle')
    pack=next(c for c in wearer.get_components_by_class(u.StaticMeshComponent) if c.get_name()=='Lifeline')
    assert carry.is_visible() and gauge(pack)>.99
    drone,=u.GameplayStatics.get_all_actors_with_tag(w,'HorizonSurveyor')
    origin=drone.get_actor_location()
    assert not u.GameplayStatics.get_all_actors_with_tag(w,'HorizonRotor')
    assert not u.GameplayStatics.get_all_actors_with_tag(w,'ValleyLine')
    camera=p.get_editor_property('player_camera_manager')
    assert not p.is_first_person() and (camera.get_camera_location()-avatar.get_actor_location()).length()>130
    assert api.tap_viewport_key(p,'P')
    yield from wait(w,.45)
    assert p.is_first_person() and (camera.get_camera_location()-avatar.get_actor_location()).length()<100
    assert api.tap_viewport_key(p,'P')
    yield from wait(w,.45)
    assert not p.is_first_person() and (camera.get_camera_location()-avatar.get_actor_location()).length()>130
    passed("Soldier pose, third-person spawn, first-person switch and return to the shoulder camera")
    assert (drone.get_actor_location()-origin).length()>2
    passed("One inspection drone patrols the industrial yard, no orbital or transit scenery")
    assert key(p,'Three')
    yield from wait(w,.85)
    assert_uniform(avatar)
    assert not carry.is_visible()
    assert any(c.get_skeletal_mesh_asset().get_name()=='SK_m4a1' and c.is_visible() and not a.get_editor_property('hidden')
        for a in all_of(w,u.Actor) for c in a.get_components_by_class(u.RylraWeaponVisual) if c.get_skeletal_mesh_asset())
    view_meshes={c.get_name():c for c in camera.get_components_by_class(u.MeshComponent)}
    hands=[view_meshes[name] for name in ('FirstPersonSleeves','FirstPersonGloves','FirstPersonItem')]
    assert not any(c.is_visible() for c in hands)
    assert api.tap_viewport_key(p,'P')
    yield from wait(w,.42)
    assert all(c.is_visible() for c in hands)
    assert hands[1].get_editor_property('leader_pose_component')==avatar.get_component_by_class(u.SkeletalMeshComponent)
    assert api.tap_viewport_key(p,'P')
    yield from wait(w,.42)
    assert not any(c.is_visible() for c in hands)
    passed("First-person hand and rifle meshes follow the pawn and hide when returning to the shoulder view")
    gear=p.get_component_by_class(u.OutlandsWeaponComponent)
    before=(gear.get_loaded_ammo(),gear.get_spare_ammo())
    heading=p.get_control_rotation()
    p.set_control_rotation(u.Rotator(pitch=61,yaw=-110,roll=0))
    api.send_key(p,'RightMouseButton',True)
    yield from wait(w,.4)
    api.send_key(p,'LeftMouseButton',True)
    yield from wait(w,.3)
    api.send_key(p,'LeftMouseButton',False)
    api.send_key(p,'RightMouseButton',False)
    yield from wait(w,.6)
    used=before[0]-gear.get_loaded_ammo()
    assert used>0 and before[1]==gear.get_spare_ammo(),(before,used,gear.get_spare_ammo())
    key(p,'R')
    yield from wait(w,3.5)
    assert (gear.get_loaded_ammo(),gear.get_spare_ammo())==(before[0],before[1]-used)
    p.set_control_rotation(heading)
    passed("Aimed fire and reload conserve ammunition under the M4A1 art")
    assert key(p,'One')
    yield from wait(w,.45)
    assert_uniform(avatar)
    assert carry.is_visible()
    passed("M4A1 artwork on the equipped rifle and animated return to a hand tool")
    assert key(p,'Tab') and f.is_open()
    assert key(p,'Escape') and not f.is_open()
    assert key(p,'M') and f.is_open()
    assert key(p,'SpaceBar') and f.is_open()
    yield from wait(w,.25)
    assert key(p,'M') and not f.is_open()
    passed("Controller input opens and closes the field book and chart")
    assert key(p,'I') and f.is_open()
    yield from wait(w,.35)
    tool=p.get_component_by_class(u.OutlandsHarvestComponent).get_tool_mesh_component()
    light=tool.get_editor_property('lighting_channels')
    assert light.channel0 and light.channel2
    passed("A held tool in the equipment portrait receives the same light as the soldier")
    food=f.get_field_state().food
    assert b.get_item_count('Ration')==1
    assert click_pack(p,480+78+36,406+33)
    yield from wait(w,.24)
    assert click_pack(p,480+218,302)
    yield from wait(w,.22)
    assert not b.get_item_count('Ration') and f.get_field_state().food>food
    assert key(p,'Tab') and not f.is_open()
    passed("Mouse selection in the inventory grid and use of a single ration")
    # A raw player-controller key never hits the Common UI action router.
    assert api.tap_viewport_key(p,'Tab') and f.is_open()
    assert api.tap_viewport_key(p,'Escape') and not f.is_open()
    assert not u.GameplayStatics.is_game_paused(w)
    assert api.tap_viewport_key(p,'Escape')
    for _ in range(8): yield
    assert u.GameplayStatics.is_game_paused(w)
    paused=u.GameplayStatics.get_time_seconds(w)
    for _ in range(5): yield
    assert u.GameplayStatics.get_time_seconds(w)==paused
    # Resolve the live row geometry at the current DPI and still click through
    # the viewport's real hit grid. Check both transitions before dismissing.
    # Capture the actual game window to force a Slate paint while paused.
    assert api.record_game_view(p,slot,0)
    assert api.click_game_button(p,menu_button(p,'Play with friends'))
    for _ in range(8): yield
    assert api.record_game_view(p,slot,1)
    assert menu_button(p,'Host shared camp') and not menu_button(p,'Play with friends')
    assert api.tap_viewport_key(p,'Escape')
    for _ in range(8): yield
    assert menu_button(p,'Play with friends') and not menu_button(p,'Host shared camp')
    assert u.GameplayStatics.is_game_paused(w) and u.GameplayStatics.get_time_seconds(w)==paused
    passed("Pointer opens Play with friends and Escape steps back without resuming")
    assert api.tap_viewport_key(p,'Escape')
    for _ in range(8): yield
    assert not u.GameplayStatics.is_game_paused(w) and u.GameplayStatics.get_time_seconds(w)>paused
    passed("Viewport Escape closes the book before pause, freezes the world and resumes")
    assert api.tap_viewport_key(p,'M') and f.is_open() and f.get_waypoint_distance()<0
    here=avatar.get_actor_location()
    for shortcut,kind in [('C','Components'),('T','Timber'),('X','Scrap'),('S','Stone')]:
        deposits=[a.get_actor_location() for a in all_of(w,u.OutlandsResourceSite)
                  if str(a.resource_type)==kind and a.remaining_units>0]
        nearest=min(((v.x-here.x)**2+(v.y-here.y)**2)**.5 for v in deposits)*.01
        assert api.tap_viewport_key(p,shortcut)
        assert abs(f.get_waypoint_distance()-nearest)<.1, (kind,f.get_waypoint_distance(),nearest)
    assert api.tap_viewport_key(p,'SpaceBar')
    yield from wait(w,.25)
    assert api.tap_viewport_key(p,'M') and not f.is_open() and f.get_waypoint_distance()>0
    assert api.tap_viewport_key(p,'M') and api.tap_viewport_key(p,'RightMouseButton')
    assert f.get_waypoint_distance()<0 and api.tap_viewport_key(p,'M')
    passed("Chart pins nearest stocked resources, keeps bearing across zoom and clears on right click")
    assert api.tap_viewport_key(p,'M')
    width,height=p.get_viewport_size()
    scale=max(.6,min(width/1440,height/900,1.8))
    # Click 1/8 sheet north and 1/8 east. The local chart centers on
    # the player here. The regional chart centers on MAWI's translated terrain.
    x=.5+(-275+466/8)*scale/width
    y=.5+(19-466/8)*scale/height
    for zoom,extent,dx,dy in [('MouseScrollUp',290,0,0),('MouseScrollDown',2016,here.x/100-8,here.y/100+236)]:
        assert api.tap_viewport_key(p,zoom)
        yield from wait(w,.25)
        assert api.click_game_view(p,x,y)
        expected=((extent/8-dx)**2+(extent/8-dy)**2)**.5
        assert abs(f.get_waypoint_distance()-expected)<2.0, (zoom,width,height,expected,f.get_waypoint_distance())
    assert api.tap_viewport_key(p,'RightMouseButton') and api.tap_viewport_key(p,'M')
    passed("Clicking the local and regional charts projects to the correct scale")
    water=f.get_field_state().water
    assert key(p,'Five') and b.get_item_count('Water')==0
    assert f.get_field_state().water>water and not f.use_item('Water')
    assert not f.queue_recipe("Fire")
    passed("Water consumed once and missing materials rejected")
    start_position=avatar.get_actor_location()
    initial_stamina=f.get_field_state().stamina
    api.send_key(p,'LeftShift',True)
    api.send_key(p,'W',True)
    yield from wait(w,1.2)
    api.send_key(p,'W',False)
    api.send_key(p,'LeftShift',False)
    displacement=(avatar.get_actor_location()-start_position).length()
    assert displacement>250 and f.get_field_state().stamina < initial_stamina, (displacement,f.get_field_state().stamina)
    passed("Movement and sprint stamina through held keys")
    yield from wait(w,.75)
    yield from gather(w,p,avatar,b,'One','Timber','Axe')
    assert key(p,'P') and p.is_first_person()
    yield from gather(w,p,avatar,b,'Two','Stone','Pickaxe')
    assert key(p,'P') and not p.is_first_person()
    assert b.get_item_count("Fiber")>0 and b.get_item_count("Ore")>0
    if b.get_item_count('Stone')>=4 and b.get_item_count('Timber')>=3:
        assert key(p,"Tab") and key(p,"Three") and key(p,"Enter")
        assert str(f.get_field_state().orders[0].recipe)=='Fire'
        assert key(p,"BackSpace") and key(p,'Tab')
        assert len(f.get_field_state().orders)==0
        passed("Fresh materials reach the camp crafting page through live input")
    before_supply=(b.get_item_count('Timber'),b.get_item_count('Stone'))
    assert key(p,'Tab') and f.is_open()
    yield from wait(w,.25)
    assert click_pack(p,974+117,149)
    for letter in 'HEARTH':assert api.tap_viewport_key(p,letter)
    assert key(p,'Enter') and f.is_open()
    yield from wait(w,.25)
    assert click_pack(p,480+215,302)
    yield from wait(w,.22)
    assert [str(r.recipe) for r in f.get_field_state().orders]==['Fire']
    assert click_pack(p,974+395,660)
    yield from wait(w,.18)
    assert not f.get_field_state().orders
    assert before_supply==(b.get_item_count('Timber'),b.get_item_count('Stone'))
    assert click_pack(p,974+455,147)
    assert click_pack(p,974+3*79.5+38,89)
    yield from wait(w,.22)
    assert key(p,'Enter') and str(f.get_field_state().orders[0].recipe)=='Fire'
    assert key(p,'BackSpace') and key(p,'Tab') and not f.is_open()
    passed("Recipe search, pointer craft, cancel and refund, clear filter and camp category")
    yield from forest_resources(w,p,avatar,b)
    for item,q in [('Timber',110),('Stone',44),('Components',20),('Scrap',70),('Fiber',22),('Seed',2),('Brine',4),('Ingot',7)]:
        b.add_item(item,q-b.get_item_count(item))
    assert f.queue_recipe("Fire") and b.get_item_count("Timber")==107
    assert f.cancel_last() and b.get_item_count("Timber")==110 and not f.cancel_last()
    assert f.queue_recipe("Fire")
    yield from wait(w,3.75)
    assert b.get_item_count("Fire")==1 and not f.queue_recipe("Water")
    passed("Timed crafting, exact refund, unlit production rejected")
    builder=p.get_component_by_class(u.OutlandsConstructionComponent)
    build.move(avatar,V(-3100,-5680,105))
    p.set_control_rotation(u.Rotator(pitch=-25,yaw=40,roll=0))
    # F is a non-consuming BindKey. It toggles mode on the next input tick.
    assert not builder.get_is_build_mode()
    api.tap_viewport_key(p,'F')
    yield from wait(w,.62)
    assert builder.get_is_build_mode()
    assert key(p,'One') and key(p,'MouseScrollDown') and builder.get_selected_piece()==build.PIECES['Wall']
    assert key(p,'MouseScrollUp') and builder.get_selected_piece()==build.PIECES['Foundation']
    yield from wait(w,.45)
    assert builder.is_preview_placeable(),builder.get_status_text()
    before=build.counts(b)
    assert key(p,'LeftMouseButton')
    yield from wait(w,.32)
    single,=build.buildings(w)
    assert single.get_record().piece==build.PIECES['Foundation']
    for k,n in before.items():
        assert b.get_item_count(k)==n-build.COSTS['Foundation'].get(k,0)
    api.tap_viewport_key(p,'F')
    yield from wait(w,.27)
    assert not builder.get_is_build_mode()
    position=single.get_actor_location()
    build.move(avatar,position+V(-240,0,110))
    assert builder.demolish_building(single)
    for k,n in before.items():b.add_item(k,n-b.get_item_count(k))
    passed("Mouse wheel selects construction pieces and one click places exactly one paid foundation")
    fixtures=build.run(p)
    passed("Eight build pieces, joints, supports, cost conservation, stairs, hinged door and collision")
    build.move(avatar,V(-3850,-5600,100))
    p.set_control_rotation(u.Rotator(pitch=0,yaw=0,roll=0))
    assert not f.place_site("Fire",V(-100,300,0),0) and b.get_item_count("Fire")==1
    assert f.use_item("Fire") and f.is_placing()
    yield from wait(w,.4)
    assert key(p,"Enter") and not f.is_placing() and b.get_item_count("Fire")==0
    passed("Visible placement preview confirmed with Enter")
    assert f.use_site() and f.queue_recipe("Water")
    build.move(avatar,V(-4450,-5400,105))
    yield from wait(w,1.0)
    assert f.get_field_state().orders[0].left==5
    build.move(avatar,V(-3850,-5600,100))
    yield from wait(w,5.75)
    assert b.get_item_count("Water")==2
    passed("Hearth placement range, fuel, paused production and resumed water supply")
    mode.set_time_of_day_hours(21.6)
    before=f.get_field_state().wetness
    yield from wait(w,1.2)
    assert f.get_storm()>.95 and mode.get_night_alpha()>.95 and f.get_field_state().wetness>before
    mode.set_time_of_day_hours(2)
    assert mode.get_night_alpha()>.95
    mode.set_time_of_day_hours(-1)
    passed("Storm exposure and light cycle through midnight")
    for kind,x,y in [('Locker',-3850,-5400), ('Generator',-4040,-5600),('Lamp',-3850,-5790)]:
        b.add_item(kind,1)
        assert f.place_site(kind,V(x,y,0),0),kind
    p.set_control_rotation(u.Rotator(pitch=0,yaw=90,roll=0))
    assert f.use_site()
    p.set_control_rotation(u.Rotator(pitch=0,yaw=180,roll=0))
    b.add_item('Fuel',1)
    assert f.use_site()
    yield from wait(w,.6)
    assert next(s for s in f.get_field_state().sites if str(s.kind)=='Lamp').powered
    assert f.use_site(True)
    yield from wait(w,.6)
    assert not next(s for s in f.get_field_state().sites if str(s.kind)=='Lamp').powered
    passed("Home assignment, generator propagation and shutdown")
    assert b.save_world()
    before=b.get_item_count("Timber")
    b.add_item("Timber",23)
    assert b.load_world() and b.get_item_count("Timber")==before
    assert len(f.get_field_state().sites)==4 and len(all_of(w,u.RylraCampActor))==4
    passed("Explicit reload replaces camp actors without duplication")
    assert api.apply_damage(p,avatar,22)
    yield from wait(w,.5)
    assert .65<gauge(pack)<.9,gauge(pack)
    passed("The illuminated pack gauge follows live health after damage")
    assert f.get_field_state().bleeding>0 and key(p,'Six')
    assert f.get_field_state().bleeding==0
    passed("Damage, bleeding and dressing through hotkey")
    assert api.apply_damage(p,avatar,500)
    yield from wait(w,1)
    assert f.get_field_state().deaths==1 and b.get_item_count("Timber")==0
    for _ in range(160):
        if p.get_controlled_pawn() and p.get_controlled_pawn()!=avatar and not f.get_field_state().respawning:break
        yield
    assert p.get_controlled_pawn() and p.get_controlled_pawn()!=avatar and not f.get_field_state().respawning, "No respawn"
    # On possession the game may have to evaluate one or two animation frames before
    # the leader skeleton leaves its reference pose. Check the actual hand and
    # retain the independent follower and mesh assertions below.
    leader=p.get_controlled_pawn().get_component_by_class(u.SkeletalMeshComponent)
    for _ in range(6):
        if (leader.get_socket_transform('hand_r',u.RelativeTransformSpace.RTS_COMPONENT).translation-V(-47.768,15.699,104.466)).length()>4:
            break
        yield
    assert_uniform(p.get_controlled_pawn())
    assert (p.get_controlled_pawn().get_actor_location()-V(-3850,-5400,100)).length()<215
    kit=next(s for s in f.get_field_state().sites if str(s.kind)=='Recovery')
    build.move(p.get_controlled_pawn(),kit.pose.translation+V(-125,0,100))
    p.set_control_rotation(u.Rotator(pitch=0,yaw=0,roll=0))
    assert f.use_site() and b.get_item_count("Timber")==before
    assert len(f.get_field_state().sites)==4
    passed("Death, lost kit, return at a locker and one-time recovery")
    b.add_item('Timber',1)
    level.editor_request_end_play()
    while editor.get_game_world(): yield
    for _ in range(12):yield
    assert api.begin_play_window(1600,900)
    w,p,b,f,avatar=yield from await_world()
    u.SystemLibrary.execute_console_command(w,'Slate.bAllowThrottling 0')
    yield from wait(w,1)
    restored={a.get_name():a.get_hits_remaining() for a in all_of(w,u.OutlandsResourceSite)
              if a.get_name().startswith('MF_')}
    assert len([v for v in restored.values() if v==3])==2,restored
    passed("A fresh PIE world restored the same partially harvested MAWI tree and boulder")
    assert b.get_item_count("Timber")==before+1 and len(f.get_field_state().sites)==4
    assert len(build.buildings(w))==9 and f.get_field_state().deaths==1
    build.verify_geometry(p)
    passed("Fresh PIE world restores dirty inventory, all structures, camp and deaths")
    mode=u.GameplayStatics.get_game_mode(w)
    director=mode.get_raider_director()
    assert director and director.is_threat_enabled()
    director.set_patrols_paused(True)
    build.move(avatar,V(-3320,-4980,100))
    p.interact()
    assert p.is_storage_open(),p.get_nearby_building()
    wood=b.get_item_count("Timber")
    crate=p.get_context_building()
    storage_id=crate.get_record().id
    assert b.move_stack(storage_id,"Timber",1,True) and b.get_item_count('Timber')==wood-1
    assert not b.move_stack(storage_id,"Timber",2,False) and not b.move_stack(storage_id,"Timber",-1,True)
    assert b.move_stack(storage_id,"Timber",1,False) and b.get_item_count('Timber')==wood
    passed("Split stack transfer and invalid quantity rejection")
    assert wood and key(p,'B') and b.get_item_count("Timber")==0
    assert key(p,'V') and b.get_item_count("Timber")==wood
    p.close_context_panels()
    passed("Shared inventory and physical stash transfer via B and V")
    b.add_item("Lock",1)
    assert key(p,"L") and crate.is_secured()
    p.interact()
    assert not p.is_storage_open() and not b.move_stack(storage_id,"Timber",1,True)
    assert key(p,"L") and not crate.is_secured() and b.get_item_count("Lock")==1
    passed("Secured storage denies access and returns one lock")
    build.move(avatar,V(-2700,-4800,140))
    yield from wait(w,.75)
    assert f.has_cover()
    door=next(a for a in build.buildings(w) if a.get_record().piece==u.OutlandsBuildPiece.DOOR)
    assert f.repair_structure(door,True) and not f.repair_structure(door,True)
    passed("Roof cover trace and one-time reinforcement")
    build.move(avatar,V(-2090,-5310,100))
    assert f.queue_recipe("Study") and not f.queue_recipe("Study")
    u.GameplayStatics.set_global_time_dilation(w,4.0)
    yield from wait(w,7)
    assert f.get_field_state().research==1 and not f.queue_recipe("GridStudy")
    assert not f.queue_recipe("Ingot")
    passed("Workbench research with duplicate and power checks")
    b.add_item("Generator",1)
    b.add_item("Fuel",1)
    b.add_item("Ingot",5)
    p.set_control_rotation(u.Rotator(pitch=0,yaw=0,roll=0))
    assert f.place_site("Generator",V(-1880,-5310,0),0) and f.use_site()
    yield from wait(w,.8)
    assert f.queue_recipe("GridStudy")
    yield from wait(w,11)
    assert f.get_field_state().research==2 and f.queue_recipe("Receiver")
    yield from wait(w,9)
    assert b.get_item_count("Receiver")==1
    assert f.place_site("Receiver",V(-2090,-5500,0),0)
    p.set_control_rotation(u.Rotator(pitch=0,yaw=-90,roll=0))
    yield from wait(w,.8)
    assert f.use_site() and not f.use_site()
    credits=mode.get_credits()
    yield from wait(w,47)
    assert f.get_field_state().relay and f.get_field_state().deliveries==1
    assert mode.get_credits()==credits+60
    passed("Powered research, timed relay call and single supply payout")
    build.move(avatar,V(-3360,-5930,100))
    p.set_control_rotation(u.Rotator(pitch=0,yaw=90,roll=0))
    b.add_item("Planter",1); b.add_item("Seed",1)
    assert f.place_site("Planter",V(-3360,-5740,0),0)
    assert f.use_site()
    mode.set_time_of_day_hours(12.2)
    yield from wait(w,99)
    bed=next(site for site in f.get_field_state().sites if str(site.kind)=='Planter')
    assert bed.progress>=1,(bed.progress,bed.fuel)
    p.set_control_rotation(u.MathLibrary.find_look_at_rotation(avatar.get_actor_location(),bed.pose.translation))
    assert f.use_site() and b.get_item_count("Produce")==4
    assert f.use_item("Produce")
    passed("Storm-irrigated crop, harvest and nutrition")
    mode.set_time_of_day_hours(-1)
    u.GameplayStatics.set_global_time_dilation(w,1.0)
    build.move(avatar,V(-3190,-1190,118))
    p.interact()
    assert p.is_market_open()
    trader=p.get_nearby_site()
    before=mode.get_credits()
    price=mode.get_buy_price(0,trader)
    assert mode.trade_quantity(p,0,True,1)==1 and mode.get_credits()==before-price
    assert mode.trade_quantity(p,0,False,1)==1
    p.close_context_panels()
    passed("Yard exchange reachable, credits paid and cargo sold")
    build.move(avatar,V(-3900,-5400,100))
    assert director.spawn_patrol_near_player(1)==1
    # The player spawns with a short damage-immunity window.
    yield from wait(w,8.0)
    assert director.get_raider_count()==1 and director.get_raider_team(0)!=director.get_player_team_id()
    hostile=director.get_raider_pawn(0)
    suit=next(s for s in all_of(w,u.RylraOperator) if s.get_parent_actor()==hostile)
    clothing=suit.get_components_by_class(u.SkeletalMeshComponent)
    assert len(clothing)==14 and all(c.get_editor_property('leader_pose_component')==hostile.get_component_by_class(u.SkeletalMeshComponent) for c in clothing)
    assert any(c.get_skeletal_mesh_asset().get_name()=='SK_RV100_Merged' for a in all_of(w,u.Actor)
        for c in a.get_components_by_class(u.RylraWeaponVisual) if c.get_skeletal_mesh_asset())
    passed("A masked patrol shares the pawn animation across 14 garments and equips its V100")
    hp=director.get_raider_health(0)
    assert director.damage_raider(0,25,True)
    assert director.get_raider_health(0) < hp, ("team damage blocked",hp,director.get_raider_health(0))
    assert director.damage_raider(0,500,True)
    yield from wait(w,3)
    assert director.get_raider_count()==0 and len(all_of(w,u.OutlandsDropSite))==1, (director.get_raider_count(), len(all_of(w,u.OutlandsDropSite)))
    passed("Hostile patrol, opposing team, defeat and loot drop")
    credits=mode.get_credits()
    previous=mode.get_day_number()
    inventory_before={str(k):v for k,v in b.get_inventory().items()}
    economy=mode.capture_economy()
    economy.set_editor_property('RemainingRunSeconds',1.5)
    mode.restore_economy(economy)
    yield from wait(w,2.75)
    assert mode.get_day_number()==previous+1 and mode.get_credits()==credits
    assert b.get_item_count("Stone")==inventory_before['Stone'] and len(build.buildings(w))==9
    passed("Dawn preserves the camp, carried materials and credit balance")
    build.move(avatar,V(1800,7530,224))
    assert f.gather_shore() and not f.gather_shore()
    assert b.get_item_count("Catch")>0 and b.get_item_count("Brine")>=2
    build.move(avatar,V(-3850,-5600,100))
    p.set_control_rotation(u.Rotator(pitch=0,yaw=0,roll=0))
    assert f.use_site() and f.queue_recipe("Meal")
    yield from wait(w,6)
    assert b.get_item_count("Meal")==2 and f.use_item("Meal")
    passed("Shore gathering, cooldown, smoked food and consumption")
    build.move(avatar,V(-3050,-5950,100))
    b.add_item("Still",1)
    b.add_item("Ore",3)
    assert f.place_site("Still",V(-2860,-5950,0),0)
    assert f.use_site()
    before=b.get_item_count("Ingot")
    assert f.queue_recipe("Ingot")
    yield from wait(w,8)
    assert b.get_item_count("Ingot")==before+2
    passed("Lit furnace refines mined ore")
    b.add_item("Coat",1)
    assert f.use_item("Coat") and f.get_field_state().coat
    build.move(avatar,V(3540,-2100,130))
    yield from wait(w,3.2)
    assert f.get_field_state().exposure>4
    assert b.save_world()
    assert b.load_world()
    assert f.get_field_state().exposure>4 and f.get_field_state().coat
    passed("Protective equipment and contamination persist through reload")
    meadow,=all_of(w,u.RylraMeadow)
    depots=[a for a in all_of(w,u.OutlandsLootSite) if str(a.get_editor_property('Outpost'))!='None']
    assert len(depots)==9
    for site in depots:
        here=site.get_actor_location()
        ground=meadow.surface_at(here)
        assert abs(ground+18-here.z)<1 and ground>-100 and site.get_units()>0,(site,here,ground)
        assert gauge(site.get_component_by_class(u.StaticMeshComponent))>.99
    supply=next(a for a in depots if str(a.get_editor_property('Outpost'))=='West Pool')
    spot=supply.get_actor_location()-supply.get_actor_forward_vector()*180
    spot.z=supply.get_actor_location().z+96
    build.move(avatar,spot)
    p.set_control_rotation(supply.get_actor_rotation())
    yield from wait(w,.35)
    assert p.get_nearby_site()==supply
    before=b.get_item_count('Components')
    p.interact()
    assert b.get_item_count('Components')==before+2 and supply.get_units()==0
    assert gauge(supply.get_component_by_class(u.StaticMeshComponent))==0
    assert b.save_world() and b.load_world() and supply.get_units()==0
    passed("Nine surveyed depots, physical pickup at West Pool, status light and empty cache save")
def finish(status,err=None):
    record(status,err)
    u.log("Rylra field test " + status + " " + str(err))
    level.editor_request_end_play()
    u.SystemLibrary.quit_editor()
def tick(dt):
    try:
        if time.monotonic()-start>300: raise TimeoutError(checks)
        next(test)
        return True
    except StopIteration:
        finish("pass")
    except BaseException as exc:
        # Let PIE collect any widget references held by the failed call.
        detail=traceback.format_exc()
        traceback.clear_frames(exc.__traceback__)
        finish("fail",detail)
    return False
record()
u.EditorPythonScripting.set_keep_python_script_alive(True)
test=run()
handle=u.register_ticker_callback(tick,.1)
