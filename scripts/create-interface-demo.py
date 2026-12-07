"""Create a project-owned T23 HUD/menu example; no new third-party assets."""
import json
import shutil
from pathlib import Path

root = Path(__file__).resolve().parent.parent
source, target = root / "assets/progress-demo", root / "assets/interface-demo"
(target / "Scenes").mkdir(parents=True, exist_ok=True)
shutil.copytree(source / "Resources", target / "Resources", dirs_exist_ok=True)

def element(id, text, kind, anchor, offset, size, font, color):
    return dict(id=id,text=text,kind=kind,anchor=anchor,offset=offset,size=size,
                font_size=font,color=color,visible=True)

for area in ("Praia", "Floresta"):
    data = json.loads((source / "Scenes" / f"{area}.scene.json").read_text(encoding="utf-8"))
    accent = [123,202,214,255] if area == "Praia" else [219,186,119,255]
    panel = [20,38,43,240] if area == "Praia" else [31,39,27,240]
    data["version"] = 16
    data["interface"] = dict(scale=1,text=[239,238,226,255],muted=[172,196,193,255],
        accent=accent,panel=panel,overlay=[9,18,22,190],menu_title="Pausa da viagem",
        inventory_title="Bolsa do explorador",crosshair=True,interaction=True,notifications=True,water=True,
        menu=[dict(action=i,label=label) for i,label in enumerate([
            "Voltar à exploração","Iniciar nova viagem","Salvar viagem","Guardar outra cópia","Retomar viagem salva","Sair do jogo"])],
        hud=[element("base-area","",1,0,[16,14],[450,76],18,panel),
             element("area","{scene}",0,0,[32,25],[400,30],24,[239,238,226,255]),
             element("camera","{camera} | {key:camera} trocar câmera",0,0,[32,60],[400,22],14,accent),
             element("bolsa","Bolsa {used}/{capacity} | livres {free}",0,2,[-20,24],[260,28],17,accent),
             element("volume","Áudio {volume}%",0,2,[-20,60],[260,24],14,[172,196,193,255]),
             element("controles","{key:forward}/{key:left}/{key:back}/{key:right} mover | {key:sprint} correr | {key:crouch} agachar | {key:jump} pular",0,6,[20,-20],[780,24],15,[239,238,226,255]),
             element("atalhos","{key:interact} interagir | {key:inventory} inventário | F8 partidas",0,6,[20,-50],[620,24],15,accent)])
    (target / "Scenes" / f"{area}.scene.json").write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding="utf-8")
project=json.loads((source / "Projeto.engine.json").read_text(encoding="utf-8"))
project.update(title="Interface de exploracao T23",game_version="0.45.0",project_id="demo-interface-t23-20261119")
(target / "Projeto.engine.json").write_text(json.dumps(project,ensure_ascii=False,indent=2),encoding="utf-8")
print(target)
