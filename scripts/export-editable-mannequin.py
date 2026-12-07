"""Convert the already baked, user-provided Mixamo assets into a self-contained editable GLB.

Uses only Python's standard library. Does not need the original FBX or Blender and does
not modify the embedded assets used by the original island.
"""
import argparse
import json
import math
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
NAMES = ['Hips', 'Spine', 'Spine1', 'Spine2', 'Neck', 'Head',
         'RightArm', 'RightForeArm', 'RightHand', 'RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase',
         'LeftArm', 'LeftForeArm', 'LeftHand', 'LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase']
PARENTS = [-1, 0, 1, 2, 3, 4, 3, 6, 7, 0, 9, 10, 11, 3, 13, 14, 0, 16, 17, 18]


class Reader:
    def __init__(self, path):
        self.data = path.read_bytes()
        self.offset = 0

    def take(self, count):
        value = self.data[self.offset:self.offset + count]
        self.offset += count
        assert len(value) == count
        return value

    def values(self, fmt):
        return struct.unpack('<' + fmt, self.take(struct.calcsize('<' + fmt)))


def multiply(a, b):
    x, y, z, w = a
    u, v, t, s = b
    return (w*u + x*s + y*t - z*v, w*v - x*t + y*s + z*u,
            w*t + x*v - y*u + z*s, w*s - x*u - y*v - z*t)


def inverse(q):
    return (-q[0], -q[1], -q[2], q[3])


def rotate(v, q):
    return multiply(multiply(q, (*v, 0)), inverse(q))[:3]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', type=Path,
                        default=ROOT / 'assets/character/editable-mannequin.character.glb')
    args = parser.parse_args()
    binary = bytearray()
    doc = {'asset': {'version': '2.0', 'generator': 'First Engine editable Mixamo converter'},
           'buffers': [{'byteLength': 0}], 'bufferViews': [], 'accessors': [], 'nodes': [],
           'meshes': [], 'skins': [], 'animations': [], 'materials': [],
           'scenes': [{'nodes': [0]}], 'scene': 0}

    def accessor(data, component, kind, count, bounds=None):
        while len(binary) % 4:
            binary.append(0)
        view = len(doc['bufferViews'])
        doc['bufferViews'].append({'buffer': 0, 'byteOffset': len(binary), 'byteLength': len(data)})
        binary.extend(data)
        item = {'bufferView': view, 'componentType': component, 'type': kind, 'count': count}
        if bounds:
            item['min'], item['max'] = bounds
        doc['accessors'].append(item)
        return len(doc['accessors']) - 1

    def floats(values, kind, count, bounds=None):
        values = list(values)
        return accessor(struct.pack('<' + str(len(values)) + 'f', *values), 5126, kind, count, bounds)

    mesh = Reader(ROOT / 'assets/character/mixamo-neutral.mesh')
    assert mesh.take(8) == b'VALEXP01'
    bones, parts = mesh.values('II')
    assert bones == 20
    rest = [mesh.values('3f') for _ in range(bones)]
    for n, name in enumerate(NAMES):
        parent = PARENTS[n]
        translation = rest[n] if parent < 0 else [a-b for a, b in zip(rest[n], rest[parent])]
        node = {'name': 'mixamorig:' + name, 'translation': translation}
        children = [i for i, p in enumerate(PARENTS) if p == n]
        if children:
            node['children'] = children
        doc['nodes'].append(node)
    inverse_bind = []
    for x, y, z in rest:
        inverse_bind.extend([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1])
    doc['skins'].append({'name': 'Mixamo20', 'joints': list(range(20)), 'skeleton': 0,
                         'inverseBindMatrices': floats(inverse_bind, 'MAT4', 20)})
    colors = [(109/255, 126/255, 129/255, 1), (88/255, 172/255, 190/255, 1)]
    for n, color in enumerate(colors):
        doc['materials'].append({'name': ['Alpha_Joints', 'Alpha_Surface'][n],
                                'pbrMetallicRoughness': {'baseColorFactor': color,
                                                       'metallicFactor': 0, 'roughnessFactor': .8}})
    for n in range(parts):
        material, vertices, indices = mesh.values('III')
        position = mesh.take(vertices*12)
        points = list(struct.iter_unpack('<3f', position))
        bounds = ([min(p[i] for p in points) for i in range(3)],
                  [max(p[i] for p in points) for i in range(3)])
        attributes = {'POSITION': accessor(position, 5126, 'VEC3', vertices, bounds),
                      'NORMAL': accessor(mesh.take(vertices*12), 5126, 'VEC3', vertices),
                      'TEXCOORD_0': accessor(mesh.take(vertices*8), 5126, 'VEC2', vertices),
                      'JOINTS_0': accessor(mesh.take(vertices*4), 5121, 'VEC4', vertices),
                      'WEIGHTS_0': accessor(mesh.take(vertices*16), 5126, 'VEC4', vertices)}
        index = accessor(mesh.take(indices*2), 5123, 'SCALAR', indices)
        doc['meshes'].append({'name': 'MannequinPart' + str(n),
                              'primitives': [{'attributes': attributes, 'indices': index,
                                              'material': material, 'mode': 4}]})
        doc['scenes'][0]['nodes'].append(len(doc['nodes']))
        doc['nodes'].append({'name': 'MannequinPart' + str(n), 'mesh': n, 'skin': 0})
    assert mesh.offset == len(mesh.data)

    def animation(name, frames, fps):
        count = len(frames)
        assert count >= 2
        time = floats((n/fps for n in range(count)), 'SCALAR', count, ([0], [(count-1)/fps]))
        clip = {'name': name, 'samplers': [], 'channels': []}
        for bone in range(20):
            positions, rotations = [], []
            for frame in frames:
                p, q = frame[bone][:3], frame[bone][3:]
                parent = PARENTS[bone]
                if parent >= 0:
                    pp, pq = frame[parent][:3], frame[parent][3:]
                    p = rotate([a-b for a, b in zip(p, pp)], inverse(pq))
                    q = multiply(inverse(pq), q)
                length = math.sqrt(sum(v*v for v in q))
                positions.extend(p)
                rotations.extend(v/length for v in q)
            for path, values, kind in [('translation', positions, 'VEC3'),
                                       ('rotation', rotations, 'VEC4')]:
                output = floats(values, kind, count)
                clip['channels'].append({'sampler': len(clip['samplers']),
                                         'target': {'node': bone, 'path': path}})
                clip['samplers'].append({'input': time, 'output': output, 'interpolation': 'LINEAR'})
        doc['animations'].append(clip)

    idle = Reader(ROOT / 'assets/character/mixamo-neutral.idle')
    assert idle.take(8) == b'VALIDL01'
    bones, count, fps = idle.values('IIf')
    animation('Idle', [[idle.values('7f') for _ in range(bones)] for _ in range(count)], fps)
    motions = Reader(ROOT / 'assets/character/mixamo-motions.anim')
    assert motions.take(8) == b'VALANM01'
    count, = motions.values('I')
    names = ['Walk', 'Run', 'Jump', 'CrouchIdle', 'CrouchDown', 'CrouchUp']
    assert count == len(names)
    for name in names:
        frames, loop, fps, distance, phase, takeoff, apex, landing = motions.values('II6f')
        animation(name, [[motions.values('7f') for _ in range(20)] for _ in range(frames)], fps)
    assert motions.offset == len(motions.data)
    while len(binary) % 4:
        binary.append(0)
    doc['buffers'][0]['byteLength'] = len(binary)
    encoded = json.dumps(doc, separators=(',', ':')).encode()
    encoded += b' ' * (-len(encoded) % 4)
    result = struct.pack('<III', 0x46546C67, 2, 12+8+len(encoded)+8+len(binary))
    result += struct.pack('<II', len(encoded), 0x4E4F534A) + encoded
    result += struct.pack('<II', len(binary), 0x004E4942) + binary
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(result)
    print('EDITABLE_CHARACTER_OK', args.output, 'bytes=', len(result), 'clips=', names)


if __name__ == '__main__':
    main()
