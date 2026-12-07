"""Create a small editable Blender scene used to validate the editor pipeline."""
import bpy,sys,importlib.util
from pathlib import Path
from mathutils import Vector
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('bridge',ROOT/'scripts/blender_addon/__init__.py');bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.name='Clareira - integracao Blender'
def material(name,color):
 m=bpy.data.materials.new(name);m.diffuse_color=(*color,1);m.use_nodes=True;m.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=(*color,1);m.node_tree.nodes.get('Principled BSDF').inputs['Roughness'].default_value=.85;return m
soil=material('Grama',(.23,.40,.21));stone=material('Pedra',(.47,.51,.48));wood=material('Madeira',(.29,.17,.09));leaf=material('Folhas',(.12,.32,.16))
def box(name,location,scale,mat,collision=True):
 bpy.ops.mesh.primitive_cube_add(size=2,location=location);o=bpy.context.object;o.name=name;o.scale=scale;o.data.materials.append(mat);o['engine_collision']=collision;return o
box('Chao',(0,0,-.18),(12,12,.18),soil)
box('Plataforma 50 cm',(3,1,.25),(1.2,1.2,.25),stone)
box('Plataforma 1,25 m',(-3,1,.625),(1.2,1.2,.625),stone)
box('Banco',(0,5,.35),(1.5,.45,.35),wood)
for i,x in enumerate([-5,5]):
 bpy.ops.mesh.primitive_cylinder_add(vertices=20,radius=.17,depth=2.2,location=(x,5,1.1));trunk=bpy.context.object;trunk.data.materials.append(wood);parts=[trunk]
 for offset,radius in [((0,0,2.5),1.35),((.55,0,2.0),.95)]:
  bpy.ops.mesh.primitive_uv_sphere_add(segments=24,ring_count=16,radius=radius,location=(x+offset[0],5,offset[2]));o=bpy.context.object;o.data.materials.append(leaf)
  for polygon in o.data.polygons:polygon.use_smooth=True
  parts.append(o)
 bpy.ops.object.select_all(action='DESELECT')
 for o in parts:o.select_set(True)
 bpy.context.view_layer.objects.active=trunk;bpy.ops.object.join();trunk.name='Arvore '+str(i+1);trunk['engine_collision']=False
bpy.ops.object.empty_add(location=(0,-4,0));bpy.context.object.name='PlayerSpawn'
out=ROOT/'assets/editor-demo';out.mkdir(exist_ok=True)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'clareira.blend'))
bridge.export_scene(out/'clareira.blender.json')
bpy.ops.wm.save_as_mainfile(filepath=str(out/'clareira.blend'))
print('EDITOR_DEMO_OK')
