"""Apply the shader and mesh settings for a local UE 5.9 asset rebuild."""
from pathlib import Path
import runpy
import unreal as u
tools=Path(u.Paths.project_dir()).resolve()/'Tools/Rylra'
for step in ('finalize_meshes','masks','cook_usage','weather_materials','wet_surfaces'):
    runpy.run_path(str(tools/(step+'.py')))
u.log('Rylra art pass complete')
