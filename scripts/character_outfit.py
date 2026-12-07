"""Reference-inspired rustic clothing, UV materials and skinned accessories.

Asset-authoring only: the game consumes the baked mesh and PNGs, without Python.
"""
import math
import numpy as np
from PIL import Image

TILES = []


def smooth(a, b, x):
    t = np.clip((x-a)/(b-a), 0, 1)
    return t*t*(3-2*t)


def materials(source, output):
    TILES.clear()
    image = Image.open(source).convert('RGB')
    w, h = image.size
    targets = [[190,174,145], [91,84,61], [99,76,57], [116,82,53]]
    for index, target in enumerate(targets):
        x, y = index % 2, index // 2
        tile = np.asarray(image.crop((x*w//2,y*h//2,(x+1)*w//2,(y+1)*h//2)).resize((512,512)), dtype=float)
        tile *= np.array(target) / tile.mean(axis=(0,1))
        TILES.append(np.clip(tile,0,255))
    TILES.append(np.clip(TILES[0]*[.78,.66,.46],0,255))  # Hemp rope.
    TILES.append(np.clip(TILES[0]*[.89,.65,.31],0,255))  # Ochre waist cloth.
    atlas = Image.new('RGB',(1536,1024))
    for i,tile in enumerate(TILES):
        atlas.paste(Image.fromarray(tile.astype(np.uint8)),((i%3)*512,(i//3)*512))
    atlas.save(output/'canvas.png',optimize=True)


def clothing(p, n, kind):
    x,y,z = p[...,0],p[...,1],p[...,2]
    tile = TILES[{1:0,2:2,3:3,4:1}[kind]]
    u = np.mod(x*2.7 + z*1.7,1)*511
    v = np.mod(y*2.7,1)*511
    color = tile[v.astype(int),u.astype(int)].copy()
    front = smooth(.0,.065,z)
    if kind == 1:
        placket = (1-smooth(.012,.020,np.abs(x)))*front
        color *= 1-placket[...,None]*.18
        buttons = np.exp(-((np.abs(x-.007)/.004)**2 + ((np.mod(y-1.03,.078)-.039)/.004)**2))
        buttons *= front*(1-smooth(1.44,1.48,y))
        color = color*(1-buttons[...,None])+np.array([104,70,40])*buttons[...,None]
        crease = (np.sin(y*115+x*30+np.sin(z*25))*np.sin(x*27+z*25))*.035
        color *= 1+crease[...,None]
    elif kind == 4:
        opening = .012+np.maximum(0,y-1.22)*.35
        edge = np.exp(-((np.abs(x)-opening-.008)/.003)**2)*front
        hem = np.exp(-((y-1.025)/.003)**2)
        stitch = (edge+hem)*(.3+.7*(np.sin(y*700+x*500)>0))
        color += stitch[...,None]*np.array([65,51,28])
        color *= 1-smooth(.13,.19,np.abs(x))[...,None]*.06
    elif kind == 2:
        patch = (1-smooth(.040,.045,np.abs(np.abs(x)-.118)))*(1-smooth(.060,.065,np.abs(y-.58)))*front
        color = color*(1-patch[...,None]*.22)+np.array([142,119,87])*patch[...,None]*.22
        stitch = np.exp(-((np.abs(y-.58)-.058)/.0025)**2)*(1-smooth(.038,.044,np.abs(np.abs(x)-.118)))*front
        color += stitch[...,None]*23
        color *= 1-smooth(.99,1.06,y)[...,None]*.16
    else:
        sole = 1-smooth(.028,.045,y)
        color = color*(1-sole[...,None])+np.array([39,33,27])*sole[...,None]
        seam = np.exp(-((y-.055)/.003)**2)
        color += seam[...,None]*np.array([40,30,17])
        laces = smooth(.025,.075,z)*np.exp(-((np.mod(y*43,1)-.5)/.075)**2)
        laces *= 1-smooth(.024,.047,np.abs(np.abs(x)-.114))
        color = color*(1-laces[...,None]*.8)+np.array([157,130,91])*laces[...,None]*.8
    return np.clip(color,0,255).astype(np.uint8)


def torso_weights(p):
    t = float(smooth(1.08,1.40,p[1]))
    return ([0,3,0,0],[1-t,t,0,0])


class Geometry:
    def __init__(self, material=3):
        self.material=material
        self.p=[]; self.n=[]; self.uv=[]; self.j=[]; self.w=[]; self.indices=[]

    def surface(self, grid, cell=0, bone=0, normals=None, double=False):
        grid=np.asarray(grid,dtype=float)
        rows,cols=grid.shape[:2]
        if normals is None:
            normals=np.cross(np.gradient(grid,axis=1),np.gradient(grid,axis=0))
        normals=np.asarray(normals,dtype=float)
        normals/=np.maximum(np.linalg.norm(normals,axis=-1,keepdims=True),.000001)
        start=len(self.p)
        for r in range(rows):
            for c in range(cols):
                p=grid[r,c]; u,v=c/(cols-1),r/(rows-1)
                if self.material==3: u,v=((cell%3)+.02+u*.96)/3,((cell//3)+.02+v*.96)/2
                joints,weights=bone(p) if callable(bone) else ([bone,0,0,0],[1,0,0,0])
                self.p.append(p);self.n.append(normals[r,c]);self.uv.append([u,v]);self.j.append(joints);self.w.append(weights)
        for r in range(rows-1):
            for c in range(cols-1):
                a=start+r*cols+c; b=a+1; d=a+cols; e=d+1
                for triangle in [[a,b,d],[b,e,d]]:
                    pa,pb,pc=[self.p[i] for i in triangle]
                    if np.dot(np.cross(pb-pa,pc-pa),sum((self.n[i] for i in triangle)))<0: triangle.reverse()
                    self.indices.extend(triangle)
                    if double:self.indices.extend(triangle[::-1])

    def tube(self, points, radius, cell=4, bone=0, sides=7):
        points=np.asarray(points,dtype=float)
        tangents=np.gradient(points,axis=0)
        tangents/=np.maximum(np.linalg.norm(tangents,axis=1,keepdims=True),.00001)
        grid=[]; normals=[]
        for i,(p,t) in enumerate(zip(points,tangents)):
            axis=np.array([0,1,0]) if abs(t[1])<.9 else np.array([0,0,1])
            u=np.cross(t,axis);u/=np.linalg.norm(u);v=np.cross(t,u)
            ring=[];normal=[]
            size=radius(i/(len(points)-1)) if callable(radius) else radius
            for a in np.linspace(0,math.tau,sides+1):
                n=u*math.cos(a)+v*math.sin(a)
                ring.append(p+n*size);normal.append(n)
            grid.append(ring);normals.append(normal)
        self.surface(grid,cell,bone,normals)

    def patch(self, corners, cell, bone=torso_weights, pleat=0):
        a,b,c,d=np.asarray(corners,dtype=float)
        grid=[]
        for v in np.linspace(0,1,14):
            row=[]
            for u in np.linspace(0,1,9):
                p=(a*(1-u)+b*u)*(1-v)+(c*(1-u)+d*u)*v
                p[2]+=math.sin(u*math.pi*6)*math.sin(v*math.pi)*pleat
                row.append(p)
            grid.append(row)
        grid=np.asarray(grid)
        normals=np.cross(np.gradient(grid,axis=1),np.gradient(grid,axis=0))
        normals[normals[...,2]<0]*=-1
        self.surface(grid,cell,bone,normals,double=True)

    def mesh(self):
        return (self.material,np.asarray(self.p,dtype='<f4'),np.asarray(self.n,dtype='<f4'),
            np.asarray(self.uv,dtype='<f4'),np.asarray(self.j,dtype=np.uint8),
            np.asarray(self.w,dtype='<f4'),np.asarray(self.indices,dtype='<u2'))


def curve(points, steps=40):
    """Catmull-Rom through the supplied garment control points."""
    points=np.asarray(points,dtype=float)
    padded=np.vstack([points[0],points,points[-1]])
    out=[]
    for t in np.linspace(0,len(points)-1,steps):
        k=min(int(t),len(points)-2); u=t-k
        a,b,c,d=padded[k:k+4]
        out.append(.5*((2*b)+(-a+c)*u+(2*a-5*b+4*c-d)*u*u+(-a+3*b-3*c+d)*u*u*u))
    return np.asarray(out)


def accessories():
    g=Geometry()
    # Folded collar and a visibly raised waistcoat edge, on both sides of the V.
    for side in [-1,1]:
        g.patch([[side*.035,1.555,.045],[side*.100,1.495,.105],
                 [side*.025,1.475,.132],[side*.060,1.420,.163]],0)
        edge=curve([[side*.023,1.035,.135],[side*.029,1.23,.155],
                    [side*.069,1.385,.161],[side*.115,1.505,.115]])
        g.tube(edge,.0028,1,torso_weights,sides=5)
        g.patch([[side*.035,1.105,.151],[side*.172,1.105,.120],
                 [side*.050,.935,.158],[side*.180,.950,.120]],1,torso_weights,.003)
        # Sleeves rolled just below the elbow: several soft folds, not a cuff painted on skin.
        for fold in range(3):
            center=np.array([side*(.525+fold*.013),1.465,-.072])
            points=[center+[0,math.cos(a)*(.055+fold*.001),math.sin(a)*(.059+fold*.001)] for a in np.linspace(0,math.tau,48)]
            g.tube(points,.010,0,7 if side<0 else 14,sides=7)
    # A small rope toggle closes the vest at the chest.
    g.tube(curve([[-.034,1.34,.172],[0,1.329,.185],[.033,1.34,.172]],18),.005,4,torso_weights)
    g.tube([[.025,1.324,.183],[.025,1.353,.183]],.007,3,torso_weights)
    # Three interwoven hemp strands around the waist, plus knot and hanging ends.
    for strand in range(3):
        points=[]
        for a in np.linspace(0,math.tau,181):
            braid=a*22+strand*math.tau/3
            offset=math.cos(braid)*.009
            points.append([math.cos(a)*(.193+offset),1.025+math.sin(braid)*.009,-.012+math.sin(a)*(.180+offset)])
        g.tube(points,.007,4,0,sides=6)
    for offset in [-.007,.007]:
        points=curve([[.070+offset,1.025,.151],[.108+offset,1.00,.180],
                      [.077+offset,.97,.185],[.084+offset,.89,.171],[.11+offset,.79,.155]])
        g.tube(points,.007,4,0)
        for strand in range(5):
            end=points[-1]
            g.tube([end,end+[.003*(strand-2),-.035,.003*math.sin(strand)]],.0018,4,0,sides=4)
    knot=[[.075+math.cos(a)*.022,1.018+math.sin(a)*.019,.172+math.sin(a*2)*.008] for a in np.linspace(0,math.tau,35)]
    g.tube(knot,.007,4,0)
    # Soft ochre cloth at the opposite hip, with an uneven, folded hem.
    g.patch([[.145,1.015,.095],[.224,.99,.040],[.17,.76,.147],[.275,.80,.083]],5,0,.014)
    # Rounded leather satchel. Its front flap and binding remain separate surfaces.
    center=np.array([-.285,.885,.115]); grid=[]; normals=[]
    for a in np.linspace(.001,math.pi-.001,22):
        row=[]; ns=[]
        for b in np.linspace(0,math.tau,41):
            ring=math.sin(a)**.45
            x=math.copysign(abs(math.cos(b))**.65,math.cos(b))*.13*ring
            z=math.copysign(abs(math.sin(b))**.7,math.sin(b))*.075*ring
            z+=math.sin(a*12+b*3)*.0025*math.sin(a)
            p=center+[x,math.cos(a)*.155,z]
            row.append(p);ns.append((p-center)/np.array([.13,.155,.075])**2)
        grid.append(row);normals.append(ns)
    g.surface(grid,3,0,normals)
    g.patch([[-.410,1.02,.166],[-.160,1.02,.166],[-.395,.891,.200],[-.175,.891,.200]],3,0,.004)
    border=curve([[-.408,1.015,.175],[-.398,.925,.200],[-.36,.89,.207],[-.235,.89,.207],[-.17,.924,.198],[-.16,1.015,.175]],50)
    g.tube(border,.0024,0,0,sides=5)
    g.patch([[-.30,.953,.211],[-.278,.953,.211],[-.30,.867,.206],[-.278,.867,.206]],3,0)
    g.tube([[-.289,.902,.213],[-.289,.911,.213]],.008,4,0)
    # Continuous diagonal strap over one shoulder and around the back to the bag.
    paths=[curve([[-.275,1.03,.183],[-.16,1.18,.177],[-.015,1.36,.178],[.147,1.515,.102],[.152,1.55,-.045]],60),
           curve([[.152,1.55,-.045],[.13,1.43,-.161],[-.06,1.23,-.170],[-.27,1.01,-.075]],45)]
    for path_index,path in enumerate(paths):
        ribbon=[]
        for i,p in enumerate(path):
            d=path[min(i+1,len(path)-1)]-path[max(0,i-1)]
            lateral=np.array([d[1],-d[0],0]);lateral/=max(np.linalg.norm(lateral),.00001)
            ribbon.append([p-lateral*.019,p+lateral*.019])
        ribbon=np.asarray(ribbon)
        normals=np.cross(np.gradient(ribbon,axis=1),np.gradient(ribbon,axis=0))
        sign=1 if path_index==0 else -1
        normals[normals[...,2]*sign<0]*=-1
        g.surface(ribbon,3,torso_weights,normals,double=True)
        for side in [0,1]:g.tube(np.asarray(ribbon)[:,side]+[0,0,.001],.0012,0,torso_weights,sides=4)
    return g.mesh()


def hair_locks():
    g=Geometry(0)
    for i in range(5):
        x=-.055+i*.026
        points=curve([[x,1.79,-.035],[x+.012,1.848,.003],
                      [x-.015,1.831,.068],[x-.012,1.788+.006*math.sin(i),.074]],28)
        g.tube(points,lambda t:.017*(math.sin(t*math.pi)*.45+.55)*(1-t*.55),bone=5,sides=9)
    return g.mesh()
