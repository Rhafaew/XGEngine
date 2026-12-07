"""Create the T22 persistent exploration example with project-owned resources."""
import json
import shutil
from pathlib import Path

root = Path(__file__).resolve().parent.parent
source = root / "assets/collectible-demo"
target = root / "assets/progress-demo"
(target / "Scenes").mkdir(parents=True, exist_ok=True)
shutil.copytree(source / "Resources", target / "Resources", dirs_exist_ok=True)
for area in ("Praia", "Floresta"):
    data = json.loads((source / "Scenes" / (area + ".scene.json")).read_text(encoding="utf-8"))
    data["objects"].append({"id":"caixa","name":"Caixa fisica persistente","local":True,
        "components":{"transform":{"position":[3,3,3],"rotation":[0,0,0,1],"scale":[.7,.7,.7]},
            "model":{"asset":"box","enabled":True,"materials":[{"slot":0,"material":"wood","override":None}]},
            "box_collider":{"enabled":True,"fit_model":True,"center":[0,0,0],"size":[1,1,1],"shape":"oriented_box","sensor":False,"layer":1,"mask":255},
            "rigid_body":{"enabled":True,"lock_rotation":False,"mass":3,"gravity_scale":1,"friction":.6,"restitution":0,"linear_damping":.05,"angular_damping":.05,"velocity":[.5,0,0]}}})
    (target / "Scenes" / (area + ".scene.json")).write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding="utf-8")
project = json.loads((source / "Projeto.engine.json").read_text(encoding="utf-8"))
project.update(version=2,title="Exploracao e partidas T22",game_version="0.44.0",project_id="demo-progress-t22-20261119")
(target / "Projeto.engine.json").write_text(json.dumps(project,ensure_ascii=False,indent=2),encoding="utf-8")
print(target)
