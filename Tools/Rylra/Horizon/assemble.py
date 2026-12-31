"""Run in the UE editor after generating the Horizon meshes and signage."""
from pathlib import Path
import runpy

for step in ('import_kit','materials'):
    runpy.run_path(str(Path(__file__).with_name(step+'.py')))
