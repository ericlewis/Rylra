"""Create the playable forest sublevel from the owner's MAWI landscape, once."""
from pathlib import Path
import unreal as u

root=Path(u.Paths.project_dir()).resolve()
dest='/Game/Rylra/Maps/L_MeadowTerrain'
source='/Game/MWMeadowForest/Maps/Source/MeadowForestBiome_Procedural'
le=u.get_editor_subsystem(u.LevelEditorSubsystem)
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
worlds=u.get_editor_subsystem(u.UnrealEditorSubsystem)
target=root/'Content/Rylra/Maps/L_MeadowTerrain.umap'
assert (root/'Rylra.uproject').exists() and not target.exists(),target
target.parent.mkdir(parents=True,exist_ok=True)
assert le.load_level(source)
assert u.EditorLoadingAndSavingUtils.save_map(worlds.get_editor_world(),dest)
assert target.is_file()
assert le.load_level(dest)
assert worlds.get_editor_world().get_path_name().split('.')[0]==dest
land=next(a for a in ed.get_all_level_actors() if isinstance(a,u.Landscape))
assert u.OutlandsWorldBuilder.grade_meadow(land),'Grading failed'
assert le.save_current_level()
assert u.OutlandsWorldBuilder.survey_meadow(land)
u.log('Arc terrain saved '+str(target))
