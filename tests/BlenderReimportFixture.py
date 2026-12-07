"""Create two actual Bridge exports for integration_journey blender, using --background --factory-startup."""
from pathlib import Path
import sys
import bpy

root = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
root.mkdir(parents=True, exist_ok=False)
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import blender_addon as bridge

bridge.register()
cube = bpy.data.objects["Cube"]
cube["engine_id"] = "phase2-blender-cube"
bpy.ops.wm.save_as_mainfile(filepath=str(root / "bridge.blend"))
for name in ("base", "updated"):
    if name == "updated":
        duplicate = cube.copy()
        bpy.context.collection.objects.link(duplicate)
        duplicate.location.x = -2
        cube.location.x = 3
        cube.data.vertices[0].co.x -= .5
        bpy.context.view_layer.update()
    if "FINISHED" not in bpy.ops.first_engine.export(filepath=str(root / (name + ".blender.json"))):
        raise RuntimeError("Bridge export failed: " + name)

import json
manifest = json.loads((root / "updated.blender.json").read_text(encoding="utf-8"))
assert len({o["id"] for o in manifest["objects"]}) == 2
assert cube["engine_id"] == "phase2-blender-cube"
assert duplicate["engine_id"] != cube["engine_id"]
