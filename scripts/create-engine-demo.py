"""Reproduce the integrated pre-E example using existing project assets only."""
from copy import deepcopy
import json
import shutil
from pathlib import Path

root = Path(__file__).resolve().parent.parent
source = root / 'assets/interface-demo'
target = root / 'assets/engine-demo'
(target / 'Scenes').mkdir(parents=True, exist_ok=True)
shutil.copytree(source / 'Resources', target / 'Resources', dirs_exist_ok=True)
shutil.copytree(root / 'assets/audio-natural/Sounds', target / 'Resources/Sounds', dirs_exist_ok=True)
shutil.copyfile(root / 'assets/character/editable-mannequin.character.glb', target / 'Resources/Manequim.character.glb')
shutil.copyfile(root / 'assets/character/canvas.png', target / 'Resources/Tecido.png')
audio_scene = json.loads((root / 'assets/audio-demo/Paisagem.scene.json').read_text(encoding='utf-8'))
character = dict(model='../Resources/Manequim.character.glb',height=1.8,yaw=0,ground_offset=0,
                 transition=.18,walk_speed=1.8,run_speed=4.8,foot_ik=True,
                 jump_takeoff=.15,jump_apex=.5,jump_landing=.9,
                 states=[dict(clip=name,rate=1) for name in ('Idle','Walk','Run','Jump','CrouchIdle','Walk')])
for area in ('Praia','Floresta'):
    data = json.loads((source / 'Scenes' / f'{area}.scene.json').read_text(encoding='utf-8'))
    data['character'] = deepcopy(character)
    data['audio'] = deepcopy(audio_scene['audio'])
    data['audio']['master'] = .65
    for cue, volume in zip(data['audio']['cues'], (.3, .25, .25, .25, .12, .35, .25, .2)):
        cue['file'] = '../Resources/' + cue['file']
        cue['volume'] = volume
    for obj in audio_scene['objects']:
        if 'audio_source' in obj['components']:
            obj = deepcopy(obj)
            obj['components']['audio_source']['file'] = '../Resources/' + obj['components']['audio_source']['file']
            audio = obj['components']['audio_source']
            audio['volume'] = .24 if audio['file'].endswith('Passaros.wav') else .28
            data['objects'].append(obj)
    for obj in data['objects']:
        if obj['id']=='switch':
            obj['components']['audio_source'] = dict(enabled=True,auto_play=False,looping=False,spatial=True,
                file='../Resources/Sounds/Madeira.wav',volume=.4,min_distance=1,range=12)
    # Keep the environment's original solid materials; the canvas atlas is an optional import sample.
    data['interface']['menu_title']='Pausa da exploração'
    data['interface']['hud'][0]['size']=[450,76]
    (target / 'Scenes' / f'{area}.scene.json').write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
project = json.loads((source / 'Projeto.engine.json').read_text(encoding='utf-8'))
project.update(title='Exploração — demonstração integrada',game_version='0.46.1',project_id='demo-engine-pre-e-20261119')
(target / 'Projeto.engine.json').write_text(json.dumps(project,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(target)
