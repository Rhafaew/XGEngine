"""Own procedural rounded trees/rocks, following the original island's shapes. Standard library only."""
import json, math, struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / 'assets/environment'
ROOT.mkdir(parents=True, exist_ok=True)

def ellipsoid(center, radius, rings=12, sectors=24):
    positions, normals = [], []
    def point(i,j):
        a,b=math.pi*i/rings,2*math.pi*j/sectors
        n=(math.sin(a)*math.cos(b),math.cos(a),math.sin(a)*math.sin(b))
        p=[center[k]+radius[k]*n[k] for k in range(3)]
        q=[n[k]/radius[k] for k in range(3)];length=math.sqrt(sum(v*v for v in q))
        return p,[v/length for v in q]
    for i in range(rings):
        for j in range(sectors):
            for tri in ((point(i,j),point(i+1,j+1),point(i+1,j)),(point(i,j),point(i,j+1),point(i+1,j+1))):
                # Correct winding for a Y-up ellipsoid; omit collapsed polar triangles.
                a,b,c=[v[0] for v in tri];u=[b[k]-a[k] for k in range(3)];v=[c[k]-a[k] for k in range(3)]
                cross=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
                if sum(q*q for q in cross)<1e-14: continue
                if sum(cross[k]*tri[0][1][k] for k in range(3))<0:tri=tri[::-1]
                for p,n in tri:positions.extend(p);normals.extend(n)
    return positions,normals

def write(name, parts, colors):
    binary=bytearray();views=[];accessors=[];primitives=[]
    for material,(positions,normals) in parts:
        indices=[]
        for data in (positions,normals):
            offset=len(binary);binary.extend(struct.pack('<'+'f'*len(data),*data));index=len(views)
            views.append({'buffer':0,'byteOffset':offset,'byteLength':len(data)*4,'target':34962})
            accessor={'bufferView':index,'componentType':5126,'count':len(data)//3,'type':'VEC3'}
            if data is positions:
                accessor['min']=[min(data[k::3]) for k in range(3)];accessor['max']=[max(data[k::3]) for k in range(3)]
            indices.append(len(accessors));accessors.append(accessor)
        primitives.append({'attributes':{'POSITION':indices[0],'NORMAL':indices[1]},'material':material})
    doc={'asset':{'version':'2.0','generator':'First Engine procedural environment'},'scene':0,
         'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0,'name':name}],'meshes':[{'primitives':primitives}],
         'materials':[{'pbrMetallicRoughness':{'baseColorFactor':[*c,1],'roughnessFactor':.95,'metallicFactor':0}} for c in colors],
         'buffers':[{'byteLength':len(binary)}],'bufferViews':views,'accessors':accessors}
    text=json.dumps(doc,separators=(',',':')).encode();text+=b' '*((-len(text))%4);binary+=b'\0'*((-len(binary))%4)
    glb=struct.pack('<III',0x46546c67,2,12+8+len(text)+8+len(binary))+struct.pack('<II',len(text),0x4e4f534a)+text+struct.pack('<II',len(binary),0x004e4942)+binary
    (ROOT/(name+'.glb')).write_bytes(glb)

# A narrow rounded trunk and layered canopies retain the island's rounded silhouette.
tree=[(0,ellipsoid((0,1.05,0),(.16,1.15,.16)))]
for i in range(3):tree.append((1+i%2,ellipsoid((math.sin(i*2.4)*.35,2.25+i*.42,math.cos(i*2.4)*.25),(1.05,1,.92))))
write('Arvore',tree,[(.37,.25,.15),(.22,.39,.19),(.28,.46,.23)])
write('Rocha',[(0,ellipsoid((0,.42,0),(.85,.56,.65)))],[(.45,.46,.42)])
