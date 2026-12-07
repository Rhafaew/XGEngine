"""Bake the user-provided Mixamo FBX with Blender's bundled Python.

blender --background --factory-startup --python scripts/build-mixamo-character.py --
    --source ".tools/assets/Animation Char/Neutral Idle.fbx"
Normal builds use the baked assets and do not require Blender or the FBX.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[1]
NAMES = ['Hips', 'Spine', 'Spine1', 'Spine2', 'Neck', 'Head',
         'RightArm', 'RightForeArm', 'RightHand', 'RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase',
         'LeftArm', 'LeftForeArm', 'LeftHand', 'LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase']
AXES = Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1)))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--source', type=Path, required=True)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    source = args.source.resolve()
    out = ROOT / 'assets/character'
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(source), automatic_bone_orientation=False)
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    meshes = sorted((o for o in bpy.data.objects if o.type == 'MESH'), key=lambda o: o.name)
    action = arm.animation_data.action
    first, last = map(round, action.frame_range)
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    bpy.context.scene.frame_set(first)
    fingers = {b.name: b.matrix_basis.copy() for b in arm.pose.bones
               if any(word in b.name for word in ['Thumb', 'Index', 'Middle', 'Ring', 'Pinky'])}
    # Keep the neutral hand pose when finger weights are grouped at the wrist.
    arm.animation_data.action = None
    for bone in arm.pose.bones:
        bone.matrix_basis = fingers.get(bone.name, Matrix.Identity(4))
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    raw = [AXES @ (o.matrix_world @ v.co) for original in meshes
           for o in [original.evaluated_get(deps)] for v in o.data.vertices]
    floor = min(p.y for p in raw)
    scale = 1.80 / (max(p.y for p in raw) - floor)

    def point(v):
        p = AXES @ v
        return Vector((p.x * scale, (p.y - floor) * scale, p.z * scale))

    rest_matrices = [AXES @ arm.matrix_world @ arm.data.bones['mixamorig:' + n].matrix_local for n in NAMES]
    rest = [point(arm.matrix_world @ arm.data.bones['mixamorig:' + n].head_local) for n in NAMES]
    rest_quats = [m.to_quaternion().normalized() for m in rest_matrices]
    by_name = {n: i for i, n in enumerate(NAMES)}

    def anchor(name):
        name = name.removeprefix('mixamorig:')
        if name in by_name:
            return by_name[name]
        if name.startswith('RightHand'):
            return 8
        if name.startswith('LeftHand'):
            return 15
        if name.startswith('Head'):
            return 5
        if name.endswith('Toe_End'):
            return 12 if name.startswith('Right') else 19
        bone = arm.data.bones['mixamorig:' + name]
        return anchor(bone.parent.name) if bone.parent else 0

    parts = []
    for original in meshes:
        evaluated = original.evaluated_get(deps)
        mesh = evaluated.to_mesh()
        mesh.calc_loop_triangles()
        normal_matrix = (AXES @ evaluated.matrix_world).to_3x3().inverted().transposed()
        groups = {g.index: anchor(g.name) for g in original.vertex_groups}
        lookup, positions, normals, joints, weights, indices = {}, [], [], [], [], []
        for triangle in mesh.loop_triangles:
            for loop_index in triangle.loops:
                vertex_index = mesh.loops[loop_index].vertex_index
                vertex = mesh.vertices[vertex_index]
                normal = (normal_matrix @ mesh.corner_normals[loop_index].vector).normalized()
                key = (vertex_index, *(round(x, 5) for x in normal))
                if key not in lookup:
                    lookup[key] = len(positions)
                    positions.append(point(evaluated.matrix_world @ vertex.co))
                    normals.append(normal)
                    merged = {}
                    for group in vertex.groups:
                        if group.group in groups:
                            joint = groups[group.group]
                            merged[joint] = merged.get(joint, 0) + group.weight
                    chosen = sorted(merged.items(), key=lambda pair: -pair[1])[:4] or [(0, 1)]
                    total = sum(w for _, w in chosen)
                    joints.append([j for j, _ in chosen] + [0] * (4 - len(chosen)))
                    weights.append([w / total for _, w in chosen] + [0] * (4 - len(chosen)))
                indices.append(lookup[key])
        evaluated.to_mesh_clear()
        assert 0 < len(positions) < 65536 and max(indices) < len(positions)
        assert all(math.isfinite(v) for p in positions for v in p)
        assert all(abs(sum(w) - 1) < .00001 for w in weights)
        assert all(math.isfinite(v) for n in normals for v in n)
        assert all(abs(sum(v * v for v in n) - 1) < .001 for n in normals)
        assert all(0 <= joint < len(rest) for influences in joints for joint in influences)
        parts.append((positions, normals, joints, weights, indices))

    def floats(stream, values):
        values = list(values)
        stream.write(struct.pack('<' + 'f' * len(values), *values))

    out.mkdir(parents=True, exist_ok=True)
    with (out / 'mixamo-neutral.mesh').open('wb') as f:
        f.write(b'VALEXP01')
        f.write(struct.pack('<II', len(rest), len(parts)))
        floats(f, (v for p in rest for v in p))
        for material, (p, n, j, w, ix) in enumerate(parts):
            f.write(struct.pack('<III', material, len(p), len(ix)))
            floats(f, (v for xyz in p for v in xyz))
            floats(f, (v for xyz in n for v in xyz))
            floats(f, (0 for _ in range(len(p) * 2)))
            f.write(bytes(joint for influences in j for joint in influences))
            floats(f, (weight for influences in w for weight in influences))
            f.write(struct.pack('<' + 'H' * len(ix), *ix))

    arm.animation_data.action = action
    with (out / 'mixamo-neutral.idle').open('wb') as f:
        f.write(b'VALIDL01')
        f.write(struct.pack('<IIf', len(rest), last - first + 1, fps))
        for frame in range(first, last + 1):
            bpy.context.scene.frame_set(frame)
            for i, name in enumerate(NAMES):
                bone = arm.pose.bones['mixamorig:' + name]
                matrix = arm.matrix_world @ bone.matrix
                p = point(matrix.translation)
                q = ((AXES @ matrix).to_quaternion().normalized() @ rest_quats[i].inverted()).normalized()
                floats(f, (*p, q.x, q.y, q.z, q.w))

    report = {'source': source.name, 'source_sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
              'source_bones': len(arm.data.bones), 'runtime_joints': NAMES, 'height_m': 1.80,
              'vertices': sum(len(p[0]) for p in parts), 'triangles': sum(len(p[-1]) // 3 for p in parts),
              'idle_frames': last - first + 1, 'idle_fps': fps, 'idle_duration': (last - first) / fps,
              'rest': [list(p) for p in rest]}
    (out / 'mixamo-neutral.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    def cpp_vec(v):
        return '{' + ', '.join(f'{float(x):.8f}f' for x in v) + '}'
    constants = {
        'explorerThighLength': (rest[10] - rest[9]).length,
        'explorerShinLength': (rest[11] - rest[10]).length,
        'explorerAnkleHeight': rest[11].y,
        'explorerUpperArmLength': (rest[7] - rest[6]).length,
        'explorerForearmLength': (rest[8] - rest[7]).length,
        'explorerPelvisHeight': rest[0].y,
        'explorerHeadTopOffset': 1.80 - rest[5].y,
    }
    header = '#pragma once\n#include "raylib.h"\n#include <array>\n\n// Generated by build-mixamo-character.py from the neutral Mixamo bind pose.\nnamespace game {\n'
    header += ''.join(f'inline constexpr float {key} = {value:.8f}f;\n' for key, value in constants.items())
    header += 'inline constexpr Vector3 explorerHipOffset = ' + cpp_vec(rest[16] - rest[0]) + ';\n'
    header += 'inline constexpr Vector3 explorerShoulderOffset = ' + cpp_vec(rest[13] - rest[3]) + ';\n'
    header += 'inline constexpr Vector3 explorerSpineOffsets[5] = {\n'
    header += ''.join('    ' + cpp_vec(rest[i + 1] - rest[i]) + ',\n' for i in range(5)) + '};\n'
    header += 'inline constexpr std::array<Vector3,20> explorerRest{{\n'
    header += ''.join('    ' + cpp_vec(p) + ',\n' for p in rest) + '}};\n} // namespace game\n'
    (ROOT / 'src/game/ExplorerRig.hpp').write_text(header, encoding='utf-8')
    print('MIXAMO_BAKE_OK', json.dumps(report))


if __name__ == '__main__':
    main()
