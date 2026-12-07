"""Create the T21 two-area pickup/inventory demo from our existing assets."""
import copy
import json
import shutil
from pathlib import Path

root = Path(__file__).resolve().parent.parent
source = root / "assets/travel-demo"
target = root / "assets/collectible-demo"
(target / "Scenes").mkdir(parents=True, exist_ok=True)
shutil.copytree(source / "Resources", target / "Resources", dirs_exist_ok=True)
colors = [(205,183,128,255), (154,103,56,255), (164,175,180,255), (118,181,103,255), (100,190,236,255)]
for area in ("Praia", "Floresta"):
    data = json.loads((source / "Scenes" / (area + ".scene.json")).read_text(encoding="utf-8"))
    data["version"] = 15
    # The first relic is on the initial sight line; E reveals the portal behind.
    # Other resources sit on the ground to exercise looking down and proximity.
    items = [("relic", "Reliquia da " + area.lower(), 0, [.65,1.2,2], [.35,.35,.35]),
             ("wood", "Madeira", 1, [-1.8,.18,2.5], [.8,.2,.25]),
             ("ore", "Minerio", 2, [1.8,.18,2.7], [.35,.35,.35]),
             ("herb", "Planta", 3, [-2.1,.25,-.5], [.2,.5,.2]),
             ("crystal", "Cristal", 4, [2,.3,-.5], [.24,.6,.24])]
    for item_id, name, kind, pos, scale in items:
        color = list(colors[kind])
        material = "item-" + item_id
        data["materials"].append({"id":material,"name":name,"values":{"color":color,"texture":"","tiling":[1,1],"roughness":.8,"metallic":.1}})
        data["objects"].append({"id":item_id,"name":name,"local":True,"collectible_override":True,
            "components":{"transform":{"position":pos,"rotation":[0,0,0,1],"scale":scale},
                "model":{"asset":"box","enabled":True,"materials":[{"slot":0,"material":material,"override":None}]},
                "collectible":{"enabled":True,"name":name,"kind":kind,"color":color,"reach":2.5}}})
    (target / "Scenes" / (area + ".scene.json")).write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding="utf-8")
project = json.loads((source / "Projeto.engine.json").read_text(encoding="utf-8"))
project.update(title="Coleta e inventario T21",game_version="0.43.0")
(target / "Projeto.engine.json").write_text(json.dumps(project,ensure_ascii=False,indent=2),encoding="utf-8")
print(target)
