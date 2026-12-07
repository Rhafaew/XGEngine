"""Unit checks for the Blender bridge's options/publication/selection using a small bpy double.

These do not claim to execute Blender or its glTF exporter.
"""
import importlib.util
from pathlib import Path
import sys
import tempfile
import types

ROOT = Path(__file__).resolve().parents[1]
class Item:
    def __init__(self, name, kind):
        self.name, self.type, self.selected = name, kind, False
        self.mode = 'OBJECT'
        self.data = types.SimpleNamespace(bones=[], materials=[])
        self.animation_data = types.SimpleNamespace(action=object(), nla_tracks=[])
    def select_set(self, value):
        self.selected = value
    def find_armature(self):
        return arm

arm, mesh, unrelated = Item('Rig', 'ARMATURE'), Item('Body', 'MESH'), Item('Other', 'EMPTY')
arm.data.bones = [types.SimpleNamespace(name='mixamorig:' + name) for name in
                 ['Hips', 'Head', 'RightUpLeg', 'RightLeg', 'RightFoot', 'LeftUpLeg', 'LeftLeg', 'LeftFoot']]
items = [arm, mesh, unrelated]
class Context:
    scene = types.SimpleNamespace(objects=items)
    view_layer = types.SimpleNamespace(objects=types.SimpleNamespace(active=arm))
    @property
    def active_object(self):
        return self.view_layer.objects.active
    @property
    def selected_objects(self):
        return [item for item in items if item.selected]

context = Context()
calls, exporter_failure = [], False
class Exporter:
    properties = {key: object() for key in ['export_force_sampling', 'export_all_influences',
                                           'export_def_bones', 'export_draco_mesh_compression_enable']}
    properties['export_animation_mode'] = types.SimpleNamespace(
        enum_items=[types.SimpleNamespace(identifier=name) for name in ['ACTIONS', 'NLA_TRACKS']])
    def get_rna_type(self):
        return types.SimpleNamespace(properties=self.properties)
    def __call__(self, **settings):
        calls.append(settings)
        Path(settings['filepath']).write_bytes(b'new exported GLB fixture')
        if exporter_failure:
            raise RuntimeError('export fixture failure')
        return {'FINISHED'}

def deselect(**kwargs):
    for item in items:
        item.select_set(False)

bpy = types.ModuleType('bpy')
bpy.context = context
bpy.types = types.SimpleNamespace(Operator=type('Operator', (), {}), Panel=type('Panel', (), {}))
bpy.props = types.SimpleNamespace(StringProperty=lambda **kwargs: None)
bpy.ops = types.SimpleNamespace(export_scene=types.SimpleNamespace(gltf=Exporter()),
                                object=types.SimpleNamespace(select_all=deselect,mode_set=lambda **kw:setattr(context.active_object,'mode',kw['mode'])))
sys.modules['bpy'] = bpy
mathutils = types.ModuleType('mathutils')
mathutils.Matrix, mathutils.Vector = lambda value: value, lambda value: value
sys.modules['mathutils'] = mathutils
extras, io = types.ModuleType('bpy_extras'), types.ModuleType('bpy_extras.io_utils')
io.ExportHelper = type('ExportHelper', (), {})
sys.modules['bpy_extras'], sys.modules['bpy_extras.io_utils'] = extras, io
spec = importlib.util.spec_from_file_location('engine_bridge', ROOT / 'scripts/blender_addon/__init__.py')
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)

def require(value, message):
    if not value:
        raise AssertionError(message)

def reset():
    global exporter_failure
    exporter_failure = False
    deselect()
    unrelated.select_set(True)
    context.view_layer.objects.active = arm
    arm.mode = 'OBJECT'
    mesh.data.materials = []
    arm.animation_data.nla_tracks = []

def failure(fn):
    try:
        fn()
    except Exception:
        return True
    return False

cases = []
with tempfile.TemporaryDirectory(prefix='engine-blender-character-') as tmp:
    target = Path(tmp) / 'Personagem.character.glb'
    def success():
        reset()
        arm.mode = 'POSE'
        bridge.export_character(target)
        require(target.read_bytes() == b'new exported GLB fixture', 'GLB nao publicado')
        require(context.selected_objects == [unrelated] and context.active_object == arm, 'Selecao alterada')
        require(arm.mode == 'POSE', 'Modo de pose nao restaurado')
        require(calls[-1]['export_skins'] and calls[-1]['export_animations'] and
                calls[-1]['export_animation_mode'] == 'ACTIONS', 'Opcoes incorretas')
    cases.append(('exportar prepara pele/clipes e restaura selecao', success))
    def rollback():
        global exporter_failure
        reset()
        target.write_bytes(b'previous version')
        exporter_failure = True
        require(failure(lambda: bridge.export_character(target)), 'Falha nao propagada')
        require(target.read_bytes() == b'previous version' and
                not list(target.parent.glob('*.tmp.glb')), 'Original ou temporario incorreto')
        require(context.selected_objects == [unrelated] and context.active_object == arm, 'Falha perdeu selecao')
    cases.append(('falha preserva original e remove somente temporario', rollback))
    def png_only():
        reset()
        before = len(calls)
        material = types.SimpleNamespace(use_nodes=True, node_tree=types.SimpleNamespace(nodes=[
            types.SimpleNamespace(type='TEX_IMAGE', image=types.SimpleNamespace(file_format='JPEG'))]))
        mesh.data.materials = [material]
        require(failure(lambda: bridge.export_character(target)) and len(calls) == before,
                'Imagem nao suportada passou ao exportador')
    cases.append(('JPEG recebe orientacao antes de exportar', png_only))
    def nla():
        reset()
        arm.animation_data.nla_tracks = [object()]
        bridge.export_character(target)
        require(calls[-1]['export_animation_mode'] == 'NLA_TRACKS', 'NLA nao selecionado')
        require(not calls[-1]['export_draco_mesh_compression_enable'], 'Compressao nao desativada')
    cases.append(('NLA usa modo disponivel sem compressao', nla))
    failed = 0
    for name, fn in cases:
        try:
            fn()
            print('[OK]', name)
        except Exception as error:
            failed += 1
            print('[FALHOU]', name, error)
    print(f'{len(cases)-failed}/{len(cases)} verificacoes da ponte de personagem passaram.')
sys.exit(1 if failed else 0)
