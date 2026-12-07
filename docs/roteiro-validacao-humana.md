# Roteiro de validação humana e externa

Consolida as etapas que os ensaios automatizados **não** cobrem: execução em outra máquina/GPU, integração com uma instalação real do Blender e avaliação humana de movimento, aparência, áudio e usabilidade. Repita este roteiro antes de considerar uma base apta à versão 1.0.

## 1. Preparação

- Máquina A (desenvolvimento): editor/`Editor.exe`, `Jogar.exe`, runtime de exportação e o [ZIP do kit](../dist/) mais recente.
- Máquina B (externa, sem ferramentas de desenvolvimento, Windows limpo ou ao menos outra GPU).
- [Blender 5.3](https://www.blender.org/) (ou a versão suportada pelo [complemento](../tools/FirstEngine-Blender.zip)).
- Registrar em cada ensaio: versão do pacote, Windows/GPU/driver, resolução, passos exatos e **esperado × observado**.

## 2. Validação Blender real

A exportação **estática** já tem ensaio real ([reimportação F2-T10](validacao-f2-t10.md#repetir-a-reimportação)). A exportação de **personagem** é coberta pelo novo ensaio abaixo (antes só existia um `bpy` falso na suíte).

```powershell
# Exportação estática (duas revisões) + reimportação pelo driver do editor.
& 'C:/Program Files/Blender Foundation/Blender 5.3/blender.exe' --background --factory-startup --python-exit-code 1 --python tests/BlenderReimportFixture.py -- .cache/blender-ensaio
& ./build/Release/integration_journey.exe blender .cache/blender-ensaio/base.blender.json .cache/blender-ensaio/updated.blender.json .cache/blender-ensaio/reopened.scene.json

# Exportação de personagem (humanoide mínimo real + validação estrutural do GLB).
& 'C:/Program Files/Blender Foundation/Blender 5.3/blender.exe' --background --factory-startup --python-exit-code 1 --python tests/BlenderCharacterExportFixture.py -- .cache/blender-character-ensaio
```

Confira depois, manualmente, no Blender com a interface aberta: instalar o `FirstEngine-Blender.zip`, exportar uma cena e um personagem próprios, reimportar no editor, conservar ajustes locais e conferir o pacote.

## 3. Validação no pacote em outra máquina

Extraia o kit inteiro, execute `Validar.cmd` e guarde o `result.json`. Depois jogue `Jogo/Jogar.exe` e confira:

| Verificação humana | Resultado esperado |
|---|---|
| Caminhar/correr/agachar/pular em terreno e margem | Contato coerente, controle confortável, animações sem torções. |
| Curvas e rampas | Apoio dos pés sem deslizamento perceptível em diferentes taxas de quadro. |
| Trocar câmera e ajustar zoom | Visibilidade utilizável e continuidade do movimento. |
| Interagir, coletar e reorganizar a bolsa | Estado correto, 16 slots, sem missão/contagem obrigatória. |
| Viajar e voltar | Itens removidos e mecanismos preservados, sem duplicação. |
| Salvar em duas áreas; fechar e carregar | Retomar a partida escolhida (posição, câmera, inventário, estado do mundo). |
| Excluir uma partida e abrir outra | Só a partida confirmada é removida. |
| Perder/retomar foco e usar Esc | Pausa previsível, sessão preservada, menu abre/fecha. |
| Ouvir passos, sons posicionais e ambiente | Volume confortável, contatos sincronizados, sem cortes/estalos. |
| Mover a pasta inteira do pacote | Continuar abrindo sem depender dos caminhos da autoria. |

## 4. Avaliação de aparência e sensação

| Área | O que conferir |
|---|---|
| Materiais (T11/T30) | Mapas normal/ORM: efeito visível, mesma iluminação no editor e no pacote, coerência após salvar/reabrir/exportar. |
| Personagem/animação (T13) | Naturalidade de repouso/caminhada/corrida/salto/agachamento/natação; apoio dos pés; transições. |
| HUD e menus (T23/F2-T07) | Legibilidade em 16:9 e 4:3, durante o movimento; ancoragem/margens corretas. |
| Áudio por grupo (F2-T08) | Isolar passos/ambiente/interações; mixagem salva presente no pacote. |
| Controles remapeados (F2-T01) | Trocar Interagir de E para F; aviso e ação corretos no editor e no pacote. |

## 5. Registro

Guardar `result.json`, capturas e um relatório curto com máquina, Windows/GPU, versão da engine, o que foi observado e qualquer divergência. Não usar os testes automatizados para aprovar automaticamente aparência, animação, áudio ou usabilidade: essas conclusões são humanas.
