"""Live PIE construction checks using the real controller and survival inventory.

Called by the Rylra test suite in a disposable Play in Editor world.
Leaves the eight piece types in the southern meadow for the save/reload phase.
"""

import unreal


ORIGIN = unreal.Vector(-2700, -4800, 0)
PIECES = {
    name: getattr(unreal.OutlandsBuildPiece, name.upper())
    for name in ("Foundation", "Wall", "Doorway", "Door", "Floor", "Stairs", "Storage", "Workbench")
}
COSTS = {
    "Foundation": {"Timber": 8, "Scrap": 2, "Stone": 4},
    "Wall": {"Timber": 6, "Scrap": 1},
    "Doorway": {"Timber": 6, "Scrap": 2},
    "Door": {"Timber": 4, "Scrap": 2, "Components": 1},
    "Floor": {"Timber": 6, "Scrap": 1},
    "Stairs": {"Timber": 8, "Scrap": 3},
    "Storage": {"Timber": 5, "Scrap": 3, "Components": 1},
    "Workbench": {"Timber": 8, "Scrap": 4, "Components": 2},
}
MATERIALS = ("Timber", "Scrap", "Components", "Stone")


def transform(x, y, z, yaw=0, pitch=0):
    return unreal.Transform(location=unreal.Vector(x, y, z),
                            rotation=unreal.Rotator(pitch=pitch, yaw=yaw, roll=0),
                            scale=unreal.Vector(1, 1, 1))


def buildings(world):
    return [actor for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.OutlandsBuilding)
            if not actor.is_preview()]


def counts(survival):
    return {name: survival.get_item_count(name) for name in MATERIALS}


def move(pawn, location):
    pawn.get_component_by_class(unreal.CharacterMovementComponent).disable_movement()
    pawn.set_actor_location(location, False, True)


def verify_geometry(player, door=None, stairs=None):
    """Trace the saved test fixtures without placing pieces or charging resources.

    Can also run by itself in a later PIE session using the automation save slot.
    """
    placed = buildings(player)

    def fixture(piece, expected):
        matches = []
        for actor in placed:
            point = actor.get_actor_location()
            if actor.get_record().piece == PIECES[piece] and all(
                    abs(value - target) < 5 for value, target in zip(
                        (point.x, point.y, point.z), expected)):
                matches.append(actor)
        assert len(matches) == 1, (piece, "saved construction fixture missing or ambiguous")
        return matches[0]

    door = door or fixture("Door", (-2550, -4800, 30))
    stairs = stairs or fixture("Stairs", (-2700, -5100, 30))

    def trace(actor, start, end):
        transform = actor.get_actor_transform()
        ignored = unreal.Array(unreal.Actor)
        ignored.extend([other for other in placed if other != actor])
        pawn = player.get_controlled_pawn()
        if pawn:
            ignored.append(pawn)
        return unreal.OutlandsPlaytestLibrary.trace_distance(
            player,
            unreal.MathLibrary.transform_location(transform, unreal.Vector(*start)),
            unreal.MathLibrary.transform_location(transform, unreal.Vector(*end)),
            ignored)

    # Each riser must have a real walkable top at 30 cm increments. The ray
    # begins 400 cm above the stair actor, so distance is 400 minus tread rise.
    for index, rise in ((0, 30), (5, 180), (9, 300)):
        x = -135 + index * 30
        distance = trace(stairs, (x, 0, 400), (x, 0, -10))
        assert distance >= 0 and abs(distance - (400 - rise)) < 3, (
            "stair tread", index, distance)

    # The former full-height side colliders would block this ray above the
    # middle tread. The visible stringer now leaves that volume open.
    distance = trace(stairs, (15, -160, 260), (15, -110, 260))
    assert distance < 0, ("invisible stair side wall", distance)

    originally_open = door.is_door_open()
    try:
        if originally_open:
            assert door.toggle_door()
        distance = trace(door, (0, -100, 130), (0, 100, 130))
        assert distance >= 0 and abs(distance - 94) < 5, ("closed door passage", distance)
        assert door.toggle_door()
        distance = trace(door, (0, -100, 130), (0, 100, 130))
        assert distance < 0, ("open door passage blocked", distance)
    finally:
        if door.is_door_open() != originally_open:
            assert door.toggle_door()

    unreal.log("[Outlands construction geometry] PASS: stair treads, clear stringer, closed/open door passage")


def run(player):
    # GameplayStatics accepts the controller as its WorldContextObject.
    world = player
    pawn = player.get_controlled_pawn()
    construction = player.get_component_by_class(unreal.OutlandsConstructionComponent)
    survival = player.get_component_by_class(unreal.OutlandsSurvivalComponent)
    assert construction and survival and survival.is_world_ready()
    assert not buildings(world), "Use a fresh isolated construction save slot"
    move(pawn, unreal.Vector(-2700, -5500, 130))

    fixtures = {}

    def place(name, where, fixture_name=None):
        before = counts(survival)
        seen = {actor.get_record().id.to_string() for actor in buildings(world)}
        assert construction.validate_placement(where, PIECES[name]), (name, construction.get_status_text())
        assert construction.place_piece_at_transform(where, PIECES[name]), (name, construction.get_status_text())
        after = counts(survival)
        for resource in MATERIALS:
            assert after[resource] == before[resource] - COSTS[name].get(resource, 0), (name, resource, before, after)
        created = [actor for actor in buildings(world) if actor.get_record().id.to_string() not in seen]
        assert len(created) == 1, (name, len(created))
        assert created[0].get_record().piece == PIECES[name]
        if fixture_name:
            fixtures[fixture_name] = created[0]
        return created[0]

    def reject(name, where):
        before = counts(survival)
        n = len(buildings(world))
        assert not construction.validate_placement(where, PIECES[name]), (name, "unexpectedly valid")
        assert not construction.place_piece_at_transform(where, PIECES[name]), (name, "placed invalid piece")
        assert counts(survival) == before and len(buildings(world)) == n, (name, "invalid placement changed state")

    reject("Wall", transform(-3000, -4500, 30))  # no slab beneath edge
    reject("Foundation", transform(-2400, -4800, 0, pitch=15))
    # Nonblocking foliage volumes span the whole meadow. A physical obstruction
    # just inside the footprint must still prevent construction on this site.
    blocker=unreal.OutlandsPlaytestLibrary.spawn_collision_box(player,
        unreal.Vector(-2580,-4800,51),unreal.Vector(18,18,46),False,False)
    assert blocker
    reject("Foundation",transform(-2700,-4800,0))
    blocker.destroy_actor()
    foundation = place("Foundation", transform(-2700, -4800, 0))
    reject("Foundation", transform(-2700, -4800, 0))  # overlap
    place("Wall", transform(-2700, -4650, 30))
    doorway = place("Doorway", transform(-2550, -4800, 30, 90))
    door = place("Door", transform(-2550, -4800, 30, 90), "door")
    place("Floor", transform(-2700, -4800, 330))
    place("Foundation", transform(-2700, -5100, 0, 90))
    assert construction.validate_placement(transform(-2850, -5100, 30, 90), PIECES["Wall"]), \
        "A wall on a rotated foundation should use that foundation's yaw"
    reject("Wall", transform(-2850, -5100, 30, 0))
    stairs = place("Stairs", transform(-2700, -5100, 30))
    assert construction.validate_placement(transform(-2550,-5100,30,90),PIECES["Wall"]), \
        "A stair can meet the wall below its landing"
    reject("Wall", transform(-2700,-4950,30,0))  # wrong side of the flight
    storage = place("Storage", transform(-3300, -4800, 0), "storage")
    workbench = place("Workbench", transform(-2100, -5100, 0), "workbench")
    for name,pose,expected in [
        ('Foundation',transform(-2700,-4800,0),9),
        ('Wall',transform(-2700,-4650,30),5),
        ('Door',transform(-2550,-4800,30,90),3),
        ('Floor',transform(-2700,-4800,330),3),
        ('Wall',transform(-2700,-4650,342),1),
        ('Stairs',transform(-2700,-5100,30),4),
        ('Floor',transform(-2700,-4800,642),0)]:
        rating=construction.get_support_strength(pose,PIECES[name])
        assert rating==expected,(name,pose,rating,expected)

    panel = next(part for part in door.get_components_by_class(unreal.StaticMeshComponent)
                 if part.get_name() == "PiecePart_00")
    closed_collision = panel.get_collision_enabled()
    assert door.toggle_door() and door.is_door_open()
    assert panel.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION
    assert door.toggle_door() and not door.is_door_open()
    assert panel.get_collision_enabled() == closed_collision
    verify_geometry(player, door, stairs)

    move(pawn, unreal.Vector(-2700, -4450, 130))
    before = counts(survival)
    assert not construction.demolish_building(foundation), "Removed a supporting foundation"
    assert counts(survival) == before and foundation in buildings(world)
    move(pawn, unreal.Vector(-2300, -4800, 130))
    assert not construction.demolish_building(doorway), "Removed an occupied doorway"
    assert doorway in buildings(world)

    unreal.log("[Outlands construction test] PASS: eight types, costs, no-charge rejections, door collision, supported dismantle")
    return fixtures


def shelter(player):
    """Stage an occupied two-bay hut and a stair landing through the normal placement rules."""
    pawn=player.get_controlled_pawn()
    survival=player.get_component_by_class(unreal.OutlandsSurvivalComponent)
    assert not buildings(player)
    assert survival.get_save_slot().startswith("Rylra_Automation_")
    tool=player.get_component_by_class(unreal.OutlandsConstructionComponent)
    for key,n in [('Timber',220),('Scrap',95),('Components',22),('Stone',61),('Ingot',8),('Lock',1)]:
        survival.add_item(key,n)
    move(pawn,unreal.Vector(-2860,-5705,112))
    def part(name,x,y,h,yaw=0):
        pose=transform(x,y,h,yaw)
        assert tool.place_piece_at_transform(pose,PIECES[name]), (name,x,y,h,yaw,tool.get_status_text())
    for x in (-3000,-2700):
        part('Foundation',x,-4800,0)
    part('Foundation',-2700,-5100,0)
    part('Foundation',-3000,-5100,0)
    part('Wall',-3150,-4800,30,-90)
    part('Wall',-2550,-4800,30,90)
    for x in (-3000,-2700):
        part('Wall',x,-4650,30,180)
    part('Doorway',-3000,-4950,30)
    part('Door',-3000,-4950,30)
    part('Wall',-2700,-4950,30)
    for x in (-3000,-2700):
        part('Floor',x,-4800,330)
    part('Stairs',-2700,-5100,30,90)
    part('Storage',-2700,-4800,30)
    part('Workbench',-3000,-4800,30)
    assert len(buildings(player))==16
    unreal.log('Rylra shelter: 16 pieces paid from the isolated review inventory')
