"""Cria uma exportacao real de personagem pela Bridge, via --background --factory-startup.

Fecha a lacuna de validacao do exportador de personagem em um Blender real: a
suíte ate aqui usava apenas um double de bpy (BlenderCharacterBridgeTests.py).
Aqui montamos o humanoide minimo exigido pela Bridge (nomes Mixamo), uma malha
vinculada com pesos, uma acao com dois quadros, chamamos o operador
first_engine.export_character e validamos a estrutura do GLB resultante.
"""
from pathlib import Path
import struct
import json
import sys
import bpy

root = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
root.mkdir(parents=True, exist_ok=False)
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import blender_addon as bridge

bridge.register()


def fail(message):
    raise RuntimeError(message)


def validate_glb(path):
    data = path.read_bytes()
    if data[:4] != b"glTF":
        fail("GLB sem magica glTF")
    (version, length) = struct.unpack("<II", data[4:12])
    if version != 2:
        fail("GLB com versao " + str(version))
    if length != len(data):
        fail("GLB com comprimento inconsistente")
    offset, json_bytes = 12, None
    while offset + 8 <= len(data):
        (clen, ctype) = struct.unpack("<II", data[offset:offset + 8])
        chunk = data[offset + 8:offset + 8 + clen]
        if ctype == 0x4E4F534A:  # 'JSON'
            json_bytes = chunk
        offset += 8 + clen
    if json_bytes is None:
        fail("GLB sem chunk JSON")
    doc = json.loads(json_bytes.decode("utf-8"))
    for required, label in (("meshes", "malhas"), ("nodes", "nos"),
                            ("skins", "peles"), ("animations", "animacoes")):
        if required not in doc or not doc[required]:
            fail("GLB sem " + label)
    return doc


# Remove os objetos padrao, preservando a luz como sentinela de selecao.
light = None
for obj in list(bpy.context.scene.objects):
    if obj.type == "LIGHT":
        light = obj
    elif obj.type in ("MESH", "CAMERA"):
        bpy.data.objects.remove(obj, do_unlink=True)

# Humanoide minimo com os nomes Mixamo exigidos.
arm_data = bpy.data.armatures.new("Rig")
arm = bpy.data.objects.new("Rig", arm_data)
bpy.context.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="EDIT")
bones = [
    ("Hips", None, (0, 0, 1.0), (0, 0, 1.15)),
    ("Head", "Hips", (0, 0, 1.15), (0, 0, 1.45)),
    ("RightUpLeg", "Hips", (0.1, 0, 1.0), (0.1, 0, 0.6)),
    ("RightLeg", "RightUpLeg", (0.1, 0, 0.6), (0.1, 0, 0.2)),
    ("RightFoot", "RightLeg", (0.1, 0, 0.2), (0.1, 0.12, 0.0)),
    ("LeftUpLeg", "Hips", (-0.1, 0, 1.0), (-0.1, 0, 0.6)),
    ("LeftLeg", "LeftUpLeg", (-0.1, 0, 0.6), (-0.1, 0, 0.2)),
    ("LeftFoot", "LeftLeg", (-0.1, 0, 0.2), (-0.1, 0.12, 0.0)),
]
for name, parent, head, tail in bones:
    bone = arm_data.edit_bones.new("mixamorig:" + name)
    bone.head, bone.tail = head, tail
    if parent:
        bone.parent = arm_data.edit_bones["mixamorig:" + parent]
bpy.ops.object.mode_set(mode="OBJECT")

# Malha vinculada com pesos ao osso Hips.
mesh_data = bpy.data.meshes.new("Body")
mesh_data.from_pydata(
    [(-0.2, 0, 0.9), (0.2, 0, 0.9), (0.2, 0, 1.1), (-0.2, 0, 1.1)],
    [],
    [(0, 1, 2, 3)],
)
mesh_data.update()
mesh = bpy.data.objects.new("Body", mesh_data)
bpy.context.collection.objects.link(mesh)
modifier = mesh.modifiers.new(name="Armature", type="ARMATURE")
modifier.object = arm
mesh.parent = arm
group = mesh.vertex_groups.new(name="mixamorig:Hips")
group.add([0, 1, 2, 3], 1.0, "REPLACE")
material = bpy.data.materials.new("Skin")
mesh.data.materials.append(material)

# Acao simples sobre o quadril para exercitar export_animations.
action = bpy.data.actions.new("Walk")
arm.animation_data_create()
arm.animation_data.action = action
bpy.ops.object.mode_set(mode="POSE")
pose_bone = arm.pose.bones["mixamorig:Hips"]
pose_bone.location = (0, 0, 0)
pose_bone.keyframe_insert(data_path="location", frame=1)
pose_bone.location = (0, 0, 0.1)
pose_bone.keyframe_insert(data_path="location", frame=10)
bpy.ops.object.mode_set(mode="OBJECT")

bpy.ops.wm.save_as_mainfile(filepath=str(root / "bridge-character.blend"))

# Selecao de sentinela e ativo na armature, como no uso real.
bpy.ops.object.select_all(action="DESELECT")
if light is not None:
    light.select_set(True)
bpy.context.view_layer.objects.active = arm

target = root / "Personagem.character.glb"
result = bpy.ops.first_engine.export_character(filepath=str(target))
if "FINISHED" not in result:
    fail("export_character nao concluiu: " + repr(result))

validate_glb(target)

selected = list(bpy.context.selected_objects)
if light is not None:
    if selected != [light]:
        fail("selecao de sentinela nao foi restaurada")
elif selected:
    fail("selecao inesperada apos exportar")
if bpy.context.view_layer.objects.active != arm:
    fail("objeto ativo nao foi restaurado")
if getattr(arm, "mode", "OBJECT") != "OBJECT":
    fail("modo do objeto nao foi restaurado")

print("BlenderCharacterExportFixture OK:", target)
