"""Rebuild the T18 demo and original synthesized placeholder sounds (Python stdlib)."""
from pathlib import Path
import json
import math
import random
import shutil
import struct
import wave

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / "assets/audio-demo"
SOUNDS = DEST / "Sounds"
SOUNDS.mkdir(parents=True, exist_ok=True)
RATE = 24000


def sound(name, seconds, kind):
    rng = random.Random(name)
    filtered = 0.0
    samples = []
    for i in range(int(RATE * seconds)):
        t = i / RATE
        noise = rng.uniform(-1, 1)
        filtered = filtered * .86 + noise * .14
        fade = min(1, t / .015, (seconds - t) / .035)
        env = math.exp(-t * (18 if kind in ("step", "stone", "wood", "land") else 7))
        if kind == "birds":
            cycle = t % .9
            value = .23 * math.sin(2 * math.pi * (2100 * t + 180 * math.sin(13 * t))) * max(0, 1 - cycle / .18)
        elif kind == "brook":
            value = filtered * (.7 + .2 * math.sin(5 * t)) + noise * .045
        elif kind == "wood":
            value = (math.sin(2 * math.pi * 170 * t) * .45 + noise * .18) * env
        elif kind == "stone":
            value = (noise * .6 + math.sin(2 * math.pi * 90 * t) * .25) * env
        elif kind == "jump":
            value = noise * .3 * math.sin(math.pi * t / seconds) ** 2
        elif kind == "land":
            value = (filtered * 1.4 + math.sin(2 * math.pi * 65 * t) * .3) * env
        elif kind in ("water", "splash", "swim"):
            value = (filtered * 1.2 + noise * .15) * math.exp(-t * 5)
        else:
            value = (filtered * .9 + noise * .35) * env
        samples.append(struct.pack("<h", int(max(-1, min(1, value * fade)) * 24000)))
    with wave.open(str(SOUNDS / f"{name}.wav"), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(b"".join(samples))


for name, seconds, kind in [("Grama", .23, "step"), ("Pedra", .22, "stone"),
                            ("Madeira", .23, "wood"), ("PassoAgua", .34, "water"),
                            ("Salto", .23, "jump"), ("Pouso", .3, "land"),
                            ("EntradaAgua", .65, "splash"), ("Natacao", .5, "swim"),
                            ("Passaros", 3.6, "birds"), ("Agua", 4, "brook")]:
    sound(name, seconds, kind)

resources = DEST / "Resources"
resources.mkdir(exist_ok=True)
for source in (ROOT / "assets/water-demo/Resources").glob("*.glb"):
    shutil.copyfile(source, resources / source.name)
scene = json.loads((ROOT / "assets/water-demo/Margens.scene.json").read_text(encoding="utf-8"))
scene["version"] = 12
scene["name"] = "Paisagem sonora T18"
scene["audio"] = {"master": .7, "terrain_surface": 0,
                  "cues": [{"file": f"Sounds/{name}.wav", "volume": .6} for name in
                           ["Grama", "Pedra", "Madeira", "PassoAgua", "Salto", "Pouso", "EntradaAgua", "Natacao"]]}
for ident, name, pos, clip in [("audio-birds", "Passaros (fonte posicional)", [-5, 2.5, 1], "Passaros"),
                               ("audio-water", "Agua (fonte posicional)", [17, 0, 4], "Agua")]:
    scene["objects"].append({"id": ident, "name": name, "local": True,
                             "components": {"transform": {"position": pos, "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
                                            "audio_source": {"enabled": True, "auto_play": True, "looping": True,
                                                             "spatial": True, "file": f"Sounds/{clip}.wav", "volume": .45,
                                                             "min_distance": 2, "range": 25}}})
(DEST / "Paisagem.scene.json").write_text(json.dumps(scene, indent=2) + "\n", encoding="utf-8")
(DEST / "Projeto.engine.json").write_text(json.dumps({"type": "first-engine-project", "version": 1,
                                                       "title": "Paisagem sonora T18", "game_version": "0.39.0",
                                                       "start_scene": "Paisagem.scene.json"}, indent=2) + "\n", encoding="utf-8")
print(DEST)
