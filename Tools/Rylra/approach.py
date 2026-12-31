"""Deterministic harvest approaches for Rylra Play in Editor checks and review captures."""
import unreal as u
import validate_construction as build

def all_of(world,cls):
    return list(u.GameplayStatics.get_all_actors_of_class(world,cls))

def tool_nodes(world, resource, tool, pawn):
    nodes = [a for a in all_of(world, u.OutlandsResourceSite)
             if str(a.resource_type) == resource and str(a.get_required_tool()) == tool and a.remaining_units > 0]
    def rank(node):
        capsule = node.get_component_by_class(u.CapsuleComponent)
        center = capsule.get_world_location()
        p = pawn.get_actor_location()
        return ((center.x-p.x)**2 + (center.y-p.y)**2, capsule.get_scaled_capsule_radius())
    return sorted(nodes, key=rank)


def ground_z(player, x, y):
    ignored = u.Array(u.Actor)
    ignored.extend([actor for actor in all_of(player, u.Actor)
                    if not isinstance(actor, u.LandscapeProxy)])
    distance = u.OutlandsPlaytestLibrary.trace_distance(
        player, u.Vector(x,y,10000), u.Vector(x,y,-10000), ignored)
    assert distance >= 0, ('No landscape below harvest approach',x,y)
    return 10000-distance


def harvest_aim_point(center, half_height, standing_z):
    return u.Vector(center.x,center.y,
        max(center.z-half_height+1, min(standing_z+25, center.z+half_height-1)))


def approach_node(player, pawn, nodes, attempt):
    assert attempt < min(32, len(nodes)*4), 'No reachable harvest node/camera angle'
    node = nodes[attempt//4]
    side = ((-1,0),(1,0),(0,-1),(0,1))[attempt%4]
    capsule = node.get_component_by_class(u.CapsuleComponent)
    center = capsule.get_world_location()
    radius = capsule.get_scaled_capsule_radius()
    half_height = capsule.get_scaled_capsule_half_height()
    x,y = center.x+side[0]*(radius+135),center.y+side[1]*(radius+135)
    standing_z = ground_z(player,x,y)+100
    build.move(pawn, u.Vector(x,y,standing_z))
    target = harvest_aim_point(center,half_height,standing_z)
    player.set_control_rotation(u.MathLibrary.find_look_at_rotation(pawn.get_actor_location(),target))
    return node,target


def aim_from_camera(player, target):
    camera = player.get_editor_property('player_camera_manager').get_camera_location()
    player.set_control_rotation(u.MathLibrary.find_look_at_rotation(camera,target))



