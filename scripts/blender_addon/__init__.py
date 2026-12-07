bl_info = {'name':'First Engine Bridge','author':'First Engine project','version':(0,2,0),'blender':(4,2,0),'location':'View3D > Sidebar > First Engine','category':'Import-Export'}
import bpy, json, uuid, os, hashlib
from pathlib import Path
from mathutils import Matrix, Vector
from bpy_extras.io_utils import ExportHelper

AXES=Matrix(((1,0,0,0),(0,0,1,0),(0,-1,0,0),(0,0,0,1)))

def export_scene(destination):
    destination=Path(destination).resolve();destination.parent.mkdir(parents=True,exist_ok=True)
    folder=destination.parent/'blender-assets';folder.mkdir(exist_ok=True)
    objects=[];assets=[];ids=set();deps=bpy.context.evaluated_depsgraph_get()
    selected=list(bpy.context.selected_objects);active=bpy.context.view_layer.objects.active
    spawn=[0,0,4]
    for o in bpy.context.scene.objects:
        if o.type=='EMPTY' and (o.name=='PlayerSpawn' or o.get('engine_type')=='spawn'):spawn=list(AXES@o.matrix_world.translation)
    for obj in list(bpy.context.scene.objects):
        if obj.type!='MESH' or obj.hide_render:continue
        if obj.find_armature():raise ValueError('Esta primeira integracao exporta apenas objetos estaticos: '+obj.name)
        key=str(obj.get('engine_id',''))
        if not key or key in ids:key=uuid.uuid4().hex;obj['engine_id']=key
        ids.add(key)
        transform=AXES@obj.matrix_world@AXES.inverted()
        position,rotation,scale=transform.decompose()
        if min(scale)<.001:raise ValueError('Aplique escalas negativas ou nulas antes de exportar: '+obj.name)
        reconstructed=Matrix.LocRotScale(position,rotation,scale)
        if max(abs(transform[i][j]-reconstructed[i][j]) for i in range(4) for j in range(4))>.0001:raise ValueError('Aplique transformacoes com cisalhamento: '+obj.name)
        mesh=bpy.data.meshes.new_from_object(obj.evaluated_get(deps),preserve_all_data_layers=True,depsgraph=deps)
        temporary=bpy.data.objects.new('_engine_export',mesh);bpy.context.collection.objects.link(temporary)
        points=[AXES@v.co for v in mesh.vertices]
        if not points: bpy.data.objects.remove(temporary,do_unlink=True);bpy.data.meshes.remove(mesh);continue
        low=[min(p[i] for p in points) for i in range(3)];high=[max(p[i] for p in points) for i in range(3)]
        file=folder/(key+'.tmp.glb')
        try:
            bpy.ops.object.select_all(action='DESELECT');temporary.select_set(True);bpy.context.view_layer.objects.active=temporary
            bpy.ops.export_scene.gltf(filepath=str(file),export_format='GLB',use_selection=True,export_animations=False,export_extras=False,export_yup=True)
            digest=hashlib.sha256(file.read_bytes()).hexdigest()[:16];final=folder/(key+'-'+digest+'.glb')
            os.replace(file,final)
        finally:
            bpy.data.objects.remove(temporary,do_unlink=True);bpy.data.meshes.remove(mesh)
            for o in selected:
                if o.name in bpy.context.view_layer.objects:o.select_set(True)
            bpy.context.view_layer.objects.active=active
        asset_id='mesh-'+key
        assets.append({'id':asset_id,'file':final.relative_to(destination.parent).as_posix(),'min':low,'max':high})
        objects.append({'id':key,'name':obj.name,'asset':asset_id,'position':list(position),'rotation':[rotation.x,rotation.y,rotation.z,rotation.w],'scale':list(scale),'collision':bool(obj.get('engine_collision',False))})
    document={'version':1,'name':bpy.context.scene.name,'source':'','blender_file':os.path.relpath(bpy.data.filepath,destination.parent).replace('\\','/') if bpy.data.filepath else '',
        'spawn':spawn,'background':[158,187,202],'sun':[.4,1,.3],'assets':assets,'objects':objects,'deleted':[]}
    temporary=destination.with_suffix(destination.suffix+'.tmp');temporary.write_text(json.dumps(document,indent=2)+'\n',encoding='utf-8');os.replace(temporary,destination)
    return document

class ENGINE_OT_prepare(bpy.types.Operator):
    bl_idname='first_engine.prepare';bl_label='Preparar objeto selecionado'
    def execute(self,context):
        for obj in context.selected_objects:
            if 'engine_id' not in obj:obj['engine_id']=uuid.uuid4().hex
            if 'engine_collision' not in obj:obj['engine_collision']=False
        return {'FINISHED'}

class ENGINE_OT_export(bpy.types.Operator,ExportHelper):
    bl_idname='first_engine.export';bl_label='Salvar e exportar para Engine'
    filename_ext='.blender.json'
    filter_glob:bpy.props.StringProperty(default='*.blender.json',options={'HIDDEN'})
    def execute(self,context):
        if not bpy.data.filepath:self.report({'ERROR'},'Salve o arquivo Blender antes de exportar.');return {'CANCELLED'}
        try:
            export_scene(self.filepath);bpy.ops.wm.save_as_mainfile(filepath=bpy.data.filepath)
        except Exception as error:self.report({'ERROR'},str(error));return {'CANCELLED'}
        self.report({'INFO'},'Cena exportada. Use Reimportar no editor da engine.');return {'FINISHED'}

def export_character(destination):
    """Export one selected humanoid and its bound meshes; preserve selection and source data."""
    obj = bpy.context.active_object
    arm = obj if obj and obj.type == 'ARMATURE' else obj.find_armature() if obj else None
    if arm is None:
        raise ValueError('Selecione a armature ou uma malha vinculada ao personagem.')
    names = {bone.name.rsplit(':', 1)[-1].lower() for bone in arm.data.bones}
    required = {'hips', 'head', 'rightupleg', 'rightleg', 'rightfoot', 'leftupleg', 'leftleg', 'leftfoot'}
    if not required.issubset(names) or len(arm.data.bones) > 128:
        raise ValueError('Use humanoide com nomes Mixamo e ate 128 ossos.')
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH' and o.find_armature() == arm]
    if not meshes:
        raise ValueError('Nenhuma malha vinculada a armature.')
    for mesh in meshes:
        for material in mesh.data.materials:
            if material and material.use_nodes:
                for node in material.node_tree.nodes:
                    if node.type == 'TEX_IMAGE' and node.image and node.image.file_format != 'PNG':
                        raise ValueError('Converta as imagens usadas pelo personagem para PNG antes de exportar.')
    if not arm.animation_data or not (arm.animation_data.action or arm.animation_data.nla_tracks):
        raise ValueError('Inclua as acoes/clipes do personagem antes de exportar.')
    selected, active = list(bpy.context.selected_objects), bpy.context.view_layer.objects.active
    old_mode = getattr(active, 'mode', 'OBJECT')
    path = Path(destination).resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name('.' + path.stem + '-' + uuid.uuid4().hex + '.tmp.glb')
    props = bpy.ops.export_scene.gltf.get_rna_type().properties
    settings = {'filepath': str(temporary), 'export_format': 'GLB', 'use_selection': True,
                'export_animations': True, 'export_skins': True, 'export_yup': True}
    # Only pass options available in the installed Blender exporter.
    for key, value in {'export_force_sampling': True, 'export_all_influences': False,
                       'export_def_bones': False, 'export_draco_mesh_compression_enable': False}.items():
        if key in props:
            settings[key] = value
    if 'export_animation_mode' in props:
        modes = {item.identifier for item in props['export_animation_mode'].enum_items}
        mode = 'NLA_TRACKS' if arm.animation_data.nla_tracks else 'ACTIONS'
        if mode in modes:
            settings['export_animation_mode'] = mode
    try:
        if old_mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        bpy.ops.object.select_all(action='DESELECT')
        for item in [arm, *meshes]:
            item.select_set(True)
        bpy.context.view_layer.objects.active = arm
        result = bpy.ops.export_scene.gltf(**settings)
        if 'FINISHED' not in result:
            raise RuntimeError('Exportador glTF nao concluiu o arquivo.')
        os.replace(temporary, path)
    finally:
        if temporary.exists():
            temporary.unlink()
        bpy.ops.object.select_all(action='DESELECT')
        for item in selected:
            item.select_set(True)
        bpy.context.view_layer.objects.active = active
        if old_mode != 'OBJECT':
            bpy.ops.object.mode_set(mode=old_mode)
    return path


class ENGINE_OT_export_character(bpy.types.Operator, ExportHelper):
    bl_idname = 'first_engine.export_character'
    bl_label = 'Exportar personagem GLB'
    filename_ext = '.character.glb'
    filter_glob: bpy.props.StringProperty(default='*.glb', options={'HIDDEN'})

    def execute(self, context):
        try:
            export_character(self.filepath)
        except Exception as error:
            self.report({'ERROR'}, str(error))
            return {'CANCELLED'}
        self.report({'INFO'}, 'Personagem exportado. Use Importar personagem GLB no editor.')
        return {'FINISHED'}


class ENGINE_PT_bridge(bpy.types.Panel):
    bl_label='First Engine';bl_idname='ENGINE_PT_bridge';bl_space_type='VIEW_3D';bl_region_type='UI';bl_category='First Engine'
    def draw(self,context):
        layout=self.layout;layout.operator('first_engine.prepare')
        obj=context.active_object
        if obj and 'engine_collision' in obj:layout.prop(obj,'["engine_collision"]',text='Colisao por caixa')
        layout.label(text='Empty PlayerSpawn: inicio do jogador')
        layout.operator('first_engine.export')
        layout.separator()
        layout.label(text='Humanoide Mixamo: acoes / NLA')
        layout.operator('first_engine.export_character')

CLASSES=(ENGINE_OT_prepare,ENGINE_OT_export,ENGINE_OT_export_character,ENGINE_PT_bridge)
def register():
    for cls in CLASSES:bpy.utils.register_class(cls)
def unregister():
    for cls in reversed(CLASSES):bpy.utils.unregister_class(cls)
