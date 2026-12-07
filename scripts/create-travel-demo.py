"""Build the portable two-area T20 example with project-owned meshes and WAV."""
import copy
import json
import math
import shutil
from pathlib import Path

root = Path(__file__).resolve().parent.parent
folder = root / "assets/travel-demo"
(folder / "Resources").mkdir(parents=True, exist_ok=True)
(folder / "Scenes").mkdir(exist_ok=True)
for source, name in [("assets/editor-demo/resources/primitives/engine-unit-box-v1.glb", "Box.glb"),
                     ("assets/environment/Arvore.glb", "Arvore.glb"),
                     ("assets/environment/Rocha.glb", "Rocha.glb"),
                     ("assets/audio-demo/Sounds/Pouso.wav", "Click.wav")]:
    shutil.copyfile(root / source, folder / "Resources" / name)
base = json.loads((root / "assets/behavior-demo/Interacoes.scene.json").read_text(encoding="utf-8"))
environment = json.loads((root / "assets/water-demo/Margens.scene.json").read_text(encoding="utf-8"))


def transform(position, scale=(1, 1, 1)):
    return {"position": position, "rotation": [0, 0, 0, 1], "scale": scale}


def behavior(actions, prompt):
    return {"enabled": True, "interactable": True, "initial_state": False, "once": False,
            "player_only": True, "prompt": prompt, "reach": 3, "cooldown": .2,
            "rules": [{"enabled": True, "event": 0, "condition": 0, "actions": actions}]}


def build(forest):
    scene = copy.deepcopy(base)
    scene["version"] = 14
    scene["name"] = "Floresta" if forest else "Praia"
    scene["spawn"] = [0, .00025, 4]
    scene["background"] = [124, 160, 165] if forest else [150, 188, 206]
    scene["lighting"].update(sun_intensity=.55, ambient_intensity=.35)
    scene["assets"] = [{"id": "box", "file": "../Resources/Box.glb", "min": [-.5, -.5, -.5], "max": [.5, .5, .5]}]
    for a in environment["assets"]:
        if a["id"] in ("Arvore", "Rocha"):
            item = copy.deepcopy(a)
            item["file"] = "../Resources/" + a["id"] + ".glb"
            scene["assets"].append(item)
    scene["objects"] = []
    heights, colors = [], []
    for z in range(33):
        for x in range(33):
            wx, wz = x - 16, z - 16
            radius = math.hypot(wx, wz)
            coast = min(1, max(0, (radius - 10) / 6))
            hill = .65 * math.sin(wx * .23) * math.cos(wz * .27) * min(1, max(0, (radius - 5) / 4))
            heights.append(round(hill - 3 * coast * coast * (3 - 2 * coast), 5))
            colors.append([.27, .40, .23] if forest else [.65, .60, .40])
    scene["terrain"] = {"cells": 32, "spacing": 1, "origin": [-16, 0, -16], "heights": heights, "colors": colors}
    water = copy.deepcopy(environment["water"])
    water.update(level=-.65, center=[0, 0], size=[96, 96])
    scene["water"] = water
    scene["materials"] = [{"id": "wood", "name": "Madeira do portal", "values": {"color": [145, 96, 49, 255], "texture": "", "tiling": [1, 1], "roughness": .85, "metallic": 0}}]
    target = "Praia.scene.json" if forest else "Floresta.scene.json"
    target_entry = "praia-entry" if forest else "forest-entry"
    entry_id = "forest-entry" if forest else "praia-entry"
    scene["objects"].append({"id": entry_id, "name": "Chegada da praia" if forest else "Chegada da floresta", "local": True,
        "components": {"transform": transform([0, .00025, 4]), "entry_point": {}}})
    scene["objects"].append({"id": "portal", "name": "Portal para " + ("Praia" if forest else "Floresta"), "local": True,
        "components": {"transform": transform([0, 1.25, 1.5], [1.8, .7, .3]),
                       "model": {"asset": "box", "enabled": True, "materials": [{"slot": 0, "material": "wood", "override": None}]},
                       "behavior": behavior([{"type": 8, "target": "", "scene": target, "entry": target_entry}], "Ir para " + ("Praia" if forest else "Floresta"))}})
    for i, (position, scale) in enumerate([([-1.1, 1.1, 1.5], [.2, 2.2, .3]), ([1.1, 1.1, 1.5], [.2, 2.2, .3]), ([0, 2.3, 1.5], [2.4, .2, .3])]):
        scene["objects"].append({"id": "post-" + str(i), "name": "Moldura do portal", "local": True,
            "components": {"transform": transform(position, scale), "model": {"asset": "box", "enabled": True, "materials": [{"slot": 0, "material": "wood", "override": None}]}}})
    positions = [(-4, -3), (4, -4), (-7, 2), (7, 1), (-5, 6), (6, 7), (-1, -7), (3, -8)] if forest else [(-6, -2), (6, -3)]
    for i, (x, z) in enumerate(positions):
        scene["objects"].append({"id": "tree-" + str(i), "name": "Arvore", "local": True,
            "components": {"transform": transform([x, heights[(z + 16) * 33 + x + 16], z]), "model": {"asset": "Arvore", "enabled": True}}})
    # The lamp remains on/off when leaving and returning during this session.
    switch = copy.deepcopy(base["objects"][1])
    switch["id"] = "switch"
    switch["name"] = "Interruptor de memoria da area"
    switch["components"]["transform"] = transform([-3, 1.2, 4], [.7, .7, .4])
    switch["components"]["model"]["materials"] = [{"slot": 0, "material": "wood", "override": None}]
    switch["components"]["behavior"]["prompt"] = "Alternar lampada da area"
    switch["components"]["audio_source"]["file"] = "../Resources/Click.wav"
    scene["objects"].append(switch)
    lamp = copy.deepcopy(base["objects"][2])
    lamp["components"]["transform"] = transform([-3, 2.2, 3])
    lamp["components"]["model"]["materials"] = [{"slot": 0, "material": "wood", "override": None}]
    scene["objects"].append(lamp)
    return scene


for name, value in [("Praia", build(False)), ("Floresta", build(True))]:
    (folder / "Scenes" / (name + ".scene.json")).write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")
(folder / "Projeto.engine.json").write_text(json.dumps({"type": "first-engine-project", "version": 1,
    "title": "Praia e Floresta T20", "game_version": "0.42.0", "start_scene": "Scenes/Praia.scene.json"}, indent=2), encoding="utf-8")
print(folder)
