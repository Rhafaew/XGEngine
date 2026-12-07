"""Bake the explorer from Quaternius' CC0 Universal Base Characters Standard.

Optional asset-authoring step, not needed to compile or play. Requires numpy and
Pillow; pass the extracted pack root with --source. Produces embedded game data.
"""
import argparse
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / '.cache/character-tools'), str(ROOT / '.cache/video-tools')]
import numpy as np
from PIL import Image


class Gltf:
    def __init__(self, path):
        self.path = path
        self.data = json.loads(path.read_text())
        self.buffers = [(path.parent / b['uri']).read_bytes() for b in self.data['buffers']]
        self.world = {}
        def visit(index, parent):
            node = self.data['nodes'][index]
            x, y, z, w = node.get('rotation', [0, 0, 0, 1])
            m = np.eye(4)
            m[:3, :3] = np.array([
                [1-2*y*y-2*z*z, 2*x*y-2*z*w, 2*x*z+2*y*w],
                [2*x*y+2*z*w, 1-2*x*x-2*z*z, 2*y*z-2*x*w],
                [2*x*z-2*y*w, 2*y*z+2*x*w, 1-2*x*x-2*y*y]]) @ np.diag(node.get('scale', [1, 1, 1]))
            m[:3, 3] = node.get('translation', [0, 0, 0])
            self.world[index] = parent @ m
            for child in node.get('children', []): visit(child, self.world[index])
        for index in self.data['scenes'][0]['nodes']: visit(index, np.eye(4))

    def accessor(self, index):
        a = self.data['accessors'][index]
        v = self.data['bufferViews'][a['bufferView']]
        dtype = np.dtype({5126:'<f4', 5123:'<u2', 5125:'<u4', 5121:'u1'}[a['componentType']])
        width = {'SCALAR':1, 'VEC2':2, 'VEC3':3, 'VEC4':4, 'MAT4':16}[a['type']]
        return np.ndarray((a['count'], width), dtype=dtype, buffer=self.buffers[v['buffer']],
            offset=v.get('byteOffset', 0)+a.get('byteOffset', 0),
            strides=(v.get('byteStride', dtype.itemsize*width), dtype.itemsize)).copy()


def smooth(a, b, v):
    t = np.clip((v-a)/(b-a), 0, 1)
    return t*t*(3-2*t)


from character_outfit import materials, clothing, accessories, hair_locks


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--source', type=Path, required=True)
    args = parser.parse_args()
    source = args.source
    model = Gltf(source/'Base Characters/Godot - UE/Superhero_Male_FullBody.gltf')
    output = ROOT/'assets/character'
    output.mkdir(parents=True, exist_ok=True)
    names = [n.get('name', '') for n in model.data['nodes']]
    bone_names = ['pelvis','spine_01','spine_02','spine_03','neck_01','Head',
        'upperarm_r','lowerarm_r','hand_r','thigh_r','calf_r','foot_r','ball_r',
        'upperarm_l','lowerarm_l','hand_l','thigh_l','calf_l','foot_l','ball_l']
    rest = np.array([model.world[names.index(name)][:3,3] for name in bone_names], dtype='<f4')
    rest[:,1] += .00951
    def remap(name):
        if name in bone_names: return bone_names.index(name)
        if name.startswith('clavicle'): return 3
        if name.endswith('_r'): return 8
        if name.endswith('_l'): return 15
        return 0
    joint_map = np.array([remap(names[i]) for i in model.data['skins'][0]['joints']], dtype=np.uint8)
    # Relax the fingers in the bind mesh before collapsing their chains to the
    # wrist. Their individual source pivots retain knuckle spacing and lengths.
    relaxed = {}
    def relax(index, parent):
        name = names[index]
        deform = parent
        if name.startswith(('index_', 'middle_', 'ring_', 'pinky_')) and 'leaf' not in name:
            segment = int(name.split('_')[1])
            angle = math.radians({1:14,2:27,3:20}[segment]) * (1 if name.endswith('_r') else -1)
            pivot = model.world[index][:3,3].copy(); pivot[1] += .00951
            c,s = math.cos(angle),math.sin(angle)
            rotation = np.array([[c,-s,0],[s,c,0],[0,0,1]])
            bend = np.eye(4); bend[:3,:3] = rotation; bend[:3,3] = pivot-rotation@pivot
            deform = parent @ bend
        relaxed[index] = deform
        for child in model.data['nodes'][index].get('children',[]): relax(child,deform)
    for index in model.data['scenes'][0]['nodes']: relax(index,np.eye(4))
    finger_deform = np.array([relaxed[i] for i in model.data['skins'][0]['joints']])
    meshes = []
    materials(output/'materials-reference.png',output)
    body_base = Image.open(source/'Base Characters/Godot - UE/T_Superhero_Male_Dark.png').convert('RGB')
    albedo = np.clip(np.asarray(body_base,dtype=float)*[1.25,1.23,1.19]+[42,28,19],0,255).astype(np.uint8)
    normal = np.array(Image.open(source/'Base Characters/Godot - UE/T_Superhero_Male_Normal.png').convert('RGB'))
    painted = np.zeros(albedo.shape[:2], dtype=bool)
    for mi, mesh in enumerate(model.data['meshes']):
        primitive = mesh['primitives'][0]
        attrs = primitive['attributes']
        positions = model.accessor(attrs['POSITION']).astype('<f4')
        positions[:,1] += .00951
        normals = model.accessor(attrs['NORMAL']).astype('<f4')
        uv = model.accessor(attrs['TEXCOORD_0']).astype('<f4')
        source_joints = model.accessor(attrs['JOINTS_0'])
        joints = joint_map[source_joints]
        weights = model.accessor(attrs['WEIGHTS_0']).astype('<f4')
        weights /= np.maximum(weights.sum(axis=1, keepdims=True), .0001)
        transforms = finger_deform[source_joints]
        positions = (np.einsum('nwij,nj->nwi',transforms[:,:,:3,:3],positions)*weights[:,:,None]
            + transforms[:,:,:3,3]*weights[:,:,None]).sum(axis=1).astype('<f4')
        normals = (np.einsum('nwij,nj->nwi',transforms[:,:,:3,:3],normals)*weights[:,:,None]).sum(axis=1).astype('<f4')
        normals /= np.maximum(np.linalg.norm(normals,axis=1,keepdims=True),.00001)
        indices = model.accessor(primitive['indices']).astype('<u2').reshape(-1)
        if mi == 2:
            main_joint = joints[np.arange(len(joints)), weights.argmax(axis=1)]
            garment = np.zeros(len(positions), dtype=np.uint8)
            # Linen shirt, open vest and rolled sleeves leave forearms exposed.
            garment[(positions[:,1] < 1.555) & (~np.isin(main_joint,[8,15]))] = 1
            garment[np.isin(main_joint,[6,7,13,14])] = 1
            garment[np.isin(main_joint,[6,7,13,14]) & (np.abs(positions[:,0])>.537)] = 0
            garment[positions[:,1] < 1.06] = 2
            garment[positions[:,1] < .245] = 3
            opening = .012+np.maximum(0,positions[:,1]-1.22)*.35
            front = positions[:,2] > .015
            vest = (garment==1) & np.isin(main_joint,[0,1,2,3,4]) & (positions[:,1]>1.025)
            vest &= (~front) | (np.abs(positions[:,0])>opening)
            garment[vest] = 4
            garment[(positions[:,1]>1.465)&front&(np.abs(positions[:,0])<.043)] = 0
            original = positions.copy()
            # Cloth has its own volume, instead of following each muscle hollow.
            shirt = garment == 1
            positions[shirt] += normals[shirt]*(.020+.003*np.sin(positions[shirt,0:1]*150))
            vest = garment == 4
            positions[vest] += normals[vest]*.023
            pants = garment == 2
            positions[pants] += normals[pants]*(.015+.004*np.sin(positions[pants,1:2]*90+positions[pants,0:1]*30))
            boots = garment == 3
            positions[boots] += normals[boots]*.009
            foot = boots & (positions[:,1] < .11)
            center = np.where(positions[foot,0]<0,-.1143,.1143)
            positions[foot,0]=center+(positions[foot,0]-center)*1.08
            positions[foot,2]=.025+(positions[foot,2]-.025)*1.04
            positions[boots,1] = np.maximum(positions[boots,1], .008)
            # Rasterize paint into the artist's UV layout, preserving the face.
            h, w = albedo.shape[:2]
            for tri in indices.reshape(-1,3):
                kinds = garment[tri]
                if not kinds.any() and original[tri,1].max()<1.56: continue
                t = uv[tri]*[w-1,h-1]
                lo = np.maximum(np.floor(t.min(axis=0)).astype(int),0)
                hi = np.minimum(np.ceil(t.max(axis=0)).astype(int),[w-1,h-1])
                if (hi<lo).any(): continue
                xx,yy = np.meshgrid(np.arange(lo[0],hi[0]+1),np.arange(lo[1],hi[1]+1))
                denom = (t[1,1]-t[2,1])*(t[0,0]-t[2,0])+(t[2,0]-t[1,0])*(t[0,1]-t[2,1])
                if abs(denom)<.00001: continue
                a=((t[1,1]-t[2,1])*(xx-t[2,0])+(t[2,0]-t[1,0])*(yy-t[2,1]))/denom
                b=((t[2,1]-t[0,1])*(xx-t[2,0])+(t[0,0]-t[2,0])*(yy-t[2,1]))/denom
                c=1-a-b
                inside=(a>=-.03)&(b>=-.03)&(c>=-.03)
                bary=np.stack([a,b,c],axis=-1)
                k=kinds[np.argmax(bary,axis=-1)]
                pos=bary@original[tri]
                norm=bary@normals[tri]
                # Classify the V at each texel, rather than snapping its edge
                # to the dominant vertex of each source triangle.
                torso=np.isin(k,[1,4])&(np.abs(pos[...,0])<.208)
                opening=.012+np.maximum(0,pos[...,1]-1.22)*.35
                vest=torso&((pos[...,2]<.015)|(np.abs(pos[...,0])>opening))
                k=np.where(torso,1,k);k=np.where(vest,4,k)
                # Short beard/stubble follows the jaw, retaining the original
                # modeled facial features, UV detail and normal map.
                face = inside & (k==0) & (pos[...,1]>1.59) & (pos[...,1]<1.685) & (pos[...,2]>.025)
                if face.any():
                    beard = (1-smooth(1.665,1.69,pos[...,1])) * smooth(.015,.04,np.abs(pos[...,0]))
                    beard = np.maximum(beard, (1-smooth(1.615,1.645,pos[...,1]))*.65)
                    noise = .65+.35*np.sin(pos[...,0]*1100)*np.sin(pos[...,1]*1300)
                    factor = 1-beard*noise*.22
                    albedo[yy[face],xx[face]] = np.clip(albedo[yy[face],xx[face]]*factor[face,None],0,255)
                for kind in (1,2,3,4):
                    mask=inside&(k==kind)
                    if not mask.any(): continue
                    albedo[yy[mask],xx[mask]]=clothing(pos[mask],norm[mask],kind)
                    normal[yy[mask],xx[mask]]=[128,128,255]
                    painted[yy[mask],xx[mask]]=True
        meshes.append((2 if mi==2 else mi,positions,normals,uv,joints,weights,indices))
    # Hair is a separate authored mesh, attached to the head bone.
    hair = Gltf(source/'Hairstyles/Origin at 0/glTF (Godot)/Hair_SimpleParted.gltf')
    for mesh in hair.data['meshes']:
        primitive=mesh['primitives'][0]; attrs=primitive['attributes']
        p=hair.accessor(attrs['POSITION']).astype('<f4')
        # Origin-at-zero variants are modeled at head height; report bounds for QA.
        print('Hair source bounds',p.min(axis=0),p.max(axis=0))
        if p[:,1].max()<.6: p+=rest[5]
        else: p[:,1]+=.00951
        # Fuller irregular silhouette and a slightly longer nape.
        low = (1-smooth(1.69,1.75,p[:,1]))*smooth(.01,.08,-p[:,2])
        p[:,1]-=low*.025
        p[:,0]*=1.07
        n=hair.accessor(attrs['NORMAL']).astype('<f4');uv=hair.accessor(attrs['TEXCOORD_0']).astype('<f4')
        j=np.full((len(p),4),5,dtype=np.uint8);weights=np.zeros((len(p),4),dtype='<f4');weights[:,0]=1
        indices=hair.accessor(primitive['indices']).astype('<u2').reshape(-1)
        meshes.append((0,p,n,uv,j,weights,indices))

    meshes.append(accessories())
    meshes.append(hair_locks())
    # Texture gutters prevent the old skin/underwear colors leaking through UV
    # island borders under bilinear/mipmap filtering.
    for _ in range(3):
        for axis in (0,1):
            for offset in (-1,1):
                expanded=np.roll(painted,offset,axis=axis)&~painted
                albedo[expanded]=np.roll(albedo,offset,axis=axis)[expanded]
                normal[expanded]=np.roll(normal,offset,axis=axis)[expanded]
                painted[expanded]=True
    albedo=Image.fromarray(albedo);albedo.save(output/'explorer-albedo.png',optimize=True)
    Image.fromarray(normal).save(output/'explorer-normal.png',optimize=True)
    Image.open(source/'Base Characters/Godot - UE/T_Hair_1_BaseColor.png').resize((512,512)).save(output/'hair.png',optimize=True)
    Image.open(source/'Base Characters/Godot - UE/T_Eye_Brown.png').save(output/'eyes.png',optimize=True)
    # Refit the superhero base into an ordinary trekking build. Apply the same
    # weighted affine bind-pose edit to body, face, hair, accessories and joints;
    # scaling just the runtime mesh would dislocate its skinning pivots.
    source_rest = rest.copy()
    scale = np.ones((20,3), dtype='<f4')
    scale[:5] = [.87, 1, .85]
    scale[5] = [1.05, .97, 1.03]
    for arm,leg,side in [(6,9,-1),(13,16,1)]:
        rest[arm,0] = side * .191
        rest[arm+1,0] = side * (.191 + .28)
        rest[arm+2,0] = side * (.191 + .28 + .255)
        scale[arm] = [.28 / abs(source_rest[arm+1,0]-source_rest[arm,0]), .70, .74]
        scale[arm+1] = [.255 / abs(source_rest[arm+2,0]-source_rest[arm+1,0]), .78, .80]
        scale[arm+2] = [.84, .87, .87]
        scale[leg] = [.86, 1, .86]
        scale[leg+1] = [.92, 1, .92]
        rest[leg:leg+4,0] *= .96
    refitted = []
    for material,p,n,uv,j,w,indices in meshes:
        edited = (((p[:,None,:]-source_rest[j])*scale[j]+rest[j])*w[:,:,None]).sum(axis=1)
        normal_edit = ((n[:,None,:]/scale[j])*w[:,:,None]).sum(axis=1)
        normal_edit /= np.maximum(np.linalg.norm(normal_edit,axis=1,keepdims=True),.00001)
        refitted.append((material,edited,normal_edit,uv,j,w,indices))
    meshes = refitted
    for material,p,n,uv,j,weights,indices in meshes:
        assert 0<len(p)<65536 and len(indices)%3==0 and indices.max()<len(p), 'Invalid mesh indices'
        assert all(np.isfinite(a).all() for a in [p,n,uv,weights]), 'Non-finite vertex data'
        assert np.allclose(np.linalg.norm(n,axis=1),1,atol=.001), 'Invalid normals'
        assert (j<20).all() and (weights>=0).all() and np.allclose(weights.sum(axis=1),1,atol=.0001), 'Invalid skin weights'
        if material==0:
            assert (p[:,1]-rest[5,1]+1.55).max()<1.80, 'Hair exceeds standing headroom'
    print('Verified indices, finite vertices, unit normals, skin weights and hair headroom.')
    with (output/'explorer.mesh').open('wb') as f:
        f.write(b'VALEXP01');f.write(struct.pack('<II',len(rest),len(meshes)));f.write(rest.tobytes())
        for material,p,n,uv,j,weights,indices in meshes:
            f.write(struct.pack('<III',material,len(p),len(indices)))
            f.write(p.astype('<f4').tobytes());f.write(n.astype('<f4').tobytes());f.write(uv.astype('<f4').tobytes())
            f.write(j.tobytes());f.write(weights.astype('<f4').tobytes());f.write(indices.tobytes())
    print('Explorer:',sum(len(p) for _,p,*_ in meshes),'vertices;',sum(len(i)//3 for *_,i in meshes),'triangles')

if __name__ == '__main__': main()
