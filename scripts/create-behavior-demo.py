"""Rebuild the small, portable T19 authoring example using project-owned assets."""
import json
import shutil
from pathlib import Path

root = Path(__file__).resolve().parent.parent
folder = root / "assets/behavior-demo"
(folder / "Resources").mkdir(parents=True, exist_ok=True)
shutil.copyfile(root / "assets/editor-demo/resources/primitives/engine-unit-box-v1.glb",
                folder / "Resources/Box.glb")
shutil.copyfile(root / "assets/audio-demo/Sounds/Pouso.wav", folder / "Resources/Click.wav")


def action(kind, target=""):
    return {"type": kind, "target": target}


def rule(event, actions, condition=0):
    return {"enabled": True, "event": event, "condition": condition, "actions": actions}


def behavior(rules, interact=True, prompt="Interagir"):
    return {"enabled": True, "interactable": interact, "initial_state": False,
            "once": False, "player_only": True, "prompt": prompt,
            "reach": 3, "cooldown": .2, "rules": rules}


def obj(ident, name, pos, scale=(1, 1, 1), color=None, solid=True):
    components = {"transform": {"position": pos, "rotation": [0, 0, 0, 1], "scale": scale}}
    if color:
        components["model"] = {"asset": "box", "enabled": True,
                               "materials": [{"slot": 0, "material": ident, "override": None}]}
    if solid:
        components["box_collider"] = {"enabled": True, "fit_model": bool(color), "center": [0, 0, 0],
                                      "size": [1, 1, 1], "shape": "oriented_box"}
    return {"id": ident, "name": name, "local": True, "components": components}


floor = obj("floor", "Piso de testes", [0, -.25, 0], [16, .5, 16], [90, 105, 110, 255])
switch = obj("switch", "Interruptor | mire e pressione E", [0, 1.25, 1.5], [1.8, .7, .4], [192, 137, 65, 255])
switch["components"]["behavior"] = behavior([
    rule(0, [action(1, "lamp"), action(3), action(6)], 2),
    rule(0, [action(2, "lamp"), action(3), action(7)], 1)], prompt="Alternar luz amarela")
switch["components"]["audio_source"] = {"enabled": True, "looping": False, "spatial": True,
    "auto_play": False, "file": "Resources/Click.wav", "volume": .7, "min_distance": 1, "range": 10}
lamp = obj("lamp", "Luz amarela do interruptor", [0, 2.6, -.3], [.25, .25, .25], [220, 195, 100, 255], False)
lamp["components"]["point_light"] = {"enabled": False, "color": [255, 190, 80], "intensity": 12, "range": 9}
sensor = obj("sensor", "Area azul | acende ao entrar e apaga ao sair", [-3, 1, 0], [3, 2, 3], solid=True)
sensor["components"]["box_collider"].update(sensor=True, layer=3, mask=255)
sensor["components"]["behavior"] = behavior([
    rule(1, [action(1, "blue"), action(6)]), rule(2, [action(2, "blue"), action(7)])], interact=False)
blue = obj("blue", "Luz azul da area", [-3, 2.4, 0], [.25, .25, .25], [70, 130, 190, 255], False)
blue["components"]["point_light"] = {"enabled": False, "color": [90, 170, 255], "intensity": 12, "range": 6}
marker = obj("marker", "Marca da area azul", [-3, .015, 0], [3, .025, 3], [45, 85, 115, 255], False)
objects = [floor, switch, lamp, sensor, blue, marker]
colors = [[90, 105, 110, 255], [192, 137, 65, 255], [220, 195, 100, 255], None,
          [70, 130, 190, 255], [45, 85, 115, 255]]
materials = [{"id": o["id"], "name": o["name"], "values": {"color": c, "texture": "", "tiling": [1, 1],
              "roughness": .8, "metallic": 0}} for o, c in zip(objects, colors) if c]
scene = {"version": 13, "name": "Laboratorio de interacoes T19", "spawn": [0, 0, 4],
         "sun": [.4, 1, .3], "background": [42, 52, 65],
         "lighting": {"sun_enabled": True, "sun_color": [255, 255, 255], "sun_intensity": .12,
                      "ambient_color": [180, 200, 230], "ambient_intensity": .16,
                      "shadow_quality": 2, "shadow_distance": 40, "shadow_bias": .0005,
                      "shadow_normal_bias": .02, "shadow_strength": .85},
         "assets": [{"id": "box", "file": "Resources/Box.glb", "min": [-.5, -.5, -.5], "max": [.5, .5, .5]}],
         "materials": materials, "objects": objects}
project = {"type": "first-engine-project", "version": 1, "title": "Interacoes T19",
           "game_version": "0.41.0", "start_scene": "Interacoes.scene.json"}
for name, value in [("Interacoes.scene.json", scene), ("Projeto.engine.json", project)]:
    (folder / name).write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")
print(folder)
