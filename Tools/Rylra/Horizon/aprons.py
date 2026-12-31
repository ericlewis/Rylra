"""Paint out procedural grass under the nine station platforms. Keep the heightfield exact."""
from pathlib import Path
import unreal as u
root=Path(u.Paths.project_dir()).resolve()
le=u.get_editor_subsystem(u.LevelEditorSubsystem)
ed=u.get_editor_subsystem(u.EditorActorSubsystem)
assert le.load_level('/Game/Rylra/Maps/L_MeadowReach')
centers=[a.get_actor_location()+a.get_actor_forward_vector()*132 for a in ed.get_all_level_actors()
         if a.get_actor_label().startswith('MR_Apron_')]
assert len(centers)==9
assert le.load_level('/Game/Rylra/Maps/L_MeadowTerrain')
land=next(a for a in ed.get_all_level_actors() if isinstance(a,u.Landscape))
survey=root/'Saved/Horizon/MeadowHeight.i16'
assert u.OutlandsWorldBuilder.survey_meadow(land)
before=survey.read_bytes()
assert u.OutlandsWorldBuilder.clear_meadow_aprons(land,centers)
assert u.OutlandsWorldBuilder.survey_meadow(land)
assert survey.read_bytes()==before
assert le.save_current_level()
u.log('Arc cleared field station platforms with unchanged elevation')
