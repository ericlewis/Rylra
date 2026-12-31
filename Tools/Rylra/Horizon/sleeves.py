"""Build a forearm-only copy for the optional first-person camera."""
import unreal as u
src='/Game/AAAModularSoldier/Modules/ModularSoldierVol_1/Meshes_UE5/MidBodyPart/Shirt/SK_ShirtSleevesB'
out='/Game/Rylra/Operator/SK_FieldSleeves'
lib=u.EditorAssetLibrary
lib.make_directory('/Game/Rylra/Operator')
shirt=lib.load_asset(src)
assert isinstance(shirt,u.SkeletalMesh)
arms=lib.load_asset(out) if lib.does_asset_exist(out) else lib.duplicate_asset(src,out)
assert u.OutlandsWorldBuilder.bake_first_person_sleeves(shirt,arms)
assert lib.save_loaded_asset(arms,False)
u.log('Arc sleeves '+str(arms.get_bounds()))
