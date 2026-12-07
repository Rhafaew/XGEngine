"""Bake the other Mixamo clips against the neutral character's canonical rig.
Run through Blender, just like build-mixamo-character.py. No Blender at runtime.
"""
import argparse, hashlib, json, math, runpy, struct, sys
from pathlib import Path
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
base = runpy.run_path(str(ROOT / 'scripts/build-mixamo-character.py'))
NAMES, AXES = base['NAMES'], base['AXES']
CLIPS = [('Walking', True), ('Standard Run', True), ('Jump', False),
         ('Crouch Idle 01', True), ('Standing To Crouched', False), ('Crouch To Stand', False)]

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--source-dir', type=Path, required=True)
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    canonical=[Vector(p) for p in json.loads((ROOT/'assets/character/mixamo-neutral.json').read_text())['rest']]
    records=[]; report=[]
    for name,loop in CLIPS:
        source=args.source_dir/(name+'.fbx')
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(source),automatic_bone_orientation=False)
        arm=next(o for o in bpy.data.objects if o.type=='ARMATURE')
        action=arm.animation_data.action
        first,last=map(round,action.frame_range)
        fps=bpy.context.scene.render.fps/bpy.context.scene.render.fps_base
        matrices=[AXES@arm.matrix_world@arm.data.bones['mixamorig:'+n].matrix_local for n in NAMES]
        raw=[m.translation for m in matrices]
        scale=(canonical[10]-canonical[9]).length/(raw[10]-raw[9]).length
        floor=raw[0].y*scale-canonical[0].y
        rest=[Vector((p.x*scale,p.y*scale-floor,p.z*scale)) for p in raw]
        assert max((p-q).length for p,q in zip(rest,canonical))<.0002, 'Incompatible skeleton: '+name
        inverse=[m.to_quaternion().normalized().inverted() for m in matrices]
        frames=[]; roots=[]; foot_heights=[]
        for frame in range(first,last+1):
            bpy.context.scene.frame_set(frame)
            pose=[]
            for i,n in enumerate(NAMES):
                matrix=AXES@arm.matrix_world@arm.pose.bones['mixamorig:'+n].matrix
                v=matrix.translation
                p=Vector((v.x*scale,v.y*scale-floor,v.z*scale))
                q=(matrix.to_quaternion().normalized()@inverse[i]).normalized()
                pose.append([p,q])
            root=pose[0][0].copy();roots.append(root)
            foot_heights.append(min(pose[11][0].y,pose[18][0].y))
            # The controller alone owns travel. Preserve skeletal bob/tuck,
            # but remove authored XZ translation and upward jump displacement.
            rise=max(0,root.y-canonical[0].y) if name=='Jump' else 0
            for p,q in pose:
                p.x-=root.x;p.z-=root.z;p.y-=rise
                assert all(math.isfinite(v) for v in (*p,*q)) and abs(q.magnitude-1)<.0001
            frames.append(pose)
        duration=(last-first)/fps
        distance=math.hypot(roots[-1].x-roots[0].x,roots[-1].z-roots[0].z)
        offset=0;takeoff=apex=landing=0
        if name in ['Walking','Standard Run']:
            # Align both cycles at the same right-foot forward contact.
            contact=min(range(len(frames)-1),key=lambda i: abs(frames[i][11][0].y-canonical[11].y)*10-frames[i][11][0].z)
            offset=contact/(last-first)
            assert distance>.5
        if name=='Jump':
            peak=max(range(len(roots)),key=lambda i: roots[i].y)
            airborne=next(i for i in range(peak) if foot_heights[i]>canonical[11].y+.04)
            touch=next(i for i in range(peak+1,len(frames)) if foot_heights[i]<canonical[11].y+.02)
            takeoff,apex,landing=airborne/fps,peak/fps,touch/fps
            assert 0<takeoff<apex<landing<duration
        seam= max((a[0]-b[0]).length for a,b in zip(frames[0],frames[-1]))
        assert not loop or seam<.001, 'Loop seam: '+name
        records.append((fps,distance,offset,takeoff,apex,landing,loop,frames))
        report.append({'source':source.name,'sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
            'frames':len(frames),'fps':fps,'duration':duration,'loop':loop,'cycle_distance':distance,
            'phase_offset':offset,'takeoff':takeoff,'apex':apex,'landing':landing,'loop_position_error':seam})
    out=ROOT/'assets/character/mixamo-motions.anim'
    with out.open('wb') as f:
        f.write(b'VALANM01');f.write(struct.pack('<I',len(records)))
        for fps,distance,offset,takeoff,apex,landing,loop,frames in records:
            f.write(struct.pack('<II6f',len(frames),int(loop),fps,distance,offset,takeoff,apex,landing))
            for pose in frames:
                for p,q in pose:f.write(struct.pack('<7f',*p,q.x,q.y,q.z,q.w))
    (out.with_suffix('.json')).write_text(json.dumps(report,indent=2)+'\n')
    print('MIXAMO_MOTIONS_OK',json.dumps(report))

if __name__=='__main__':main()
