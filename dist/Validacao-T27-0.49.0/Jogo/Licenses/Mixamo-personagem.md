# Personagem atual — manequim Mixamo

O jogo usa o manequim azul neutro originalmente fornecido em [Neutral Idle.fbx](../../.tools/assets/Animation%20Char/Neutral%20Idle.fbx), obtido pelo usuário no Mixamo. Os recursos convertidos abaixo permitem executar o projeto sem depender da presença desse FBX.

## Recurso editável da T13

O [GLB do manequim](editable-mannequin.character.glb) deriva das mesmas malhas/poses já convertidas e contém skin de 20 ossos, duas superfícies e sete clips (Idle, Walk, Run, Jump, CrouchIdle, CrouchDown, CrouchUp). Foi gerado pelo [conversor independente de Blender/FBX](../../scripts/export-editable-mannequin.py); os recursos embutidos anteriores não são regravados. A origem e as condições Mixamo descritas neste documento continuam aplicáveis.

No editor, **Personagem e animações → Criar recurso do manequim** copia esse GLB do executável para o projeto. Os estados e seus ritmos/transições ficam na cena; o arquivo de personagem é reutilizado como recurso. **Importar personagem GLB** aceita outros humanoides pelo [fluxo e limites documentados da T13](../../docs/editor.md#t13--personagens-e-animações-como-recursos). A ilha original conserva o fluxo embutido anterior.

## Conversão original

- SHA-256 da origem: `f5c8f15d3b6244debeedd02f07e31750b09f67cdd43a39ecbb090ffc7794b38c`.
- Duas superfícies: `Alpha_Joints` e `Alpha_Surface`, com cores sólidas e sem imagens de textura no FBX.
- Malha convertida: 31.604 vértices, 55.320 triângulos e altura normalizada de 1,80 m.
- Animação: `Armature|mixamo.com|Layer0`, 264 quadros a 30 FPS, aproximadamente 8,77 segundos de repouso em ciclo.
- Origem com 65 ossos, adaptada às 20 articulações usadas pelo jogo. Os dedos são fixados na pose relaxada do primeiro quadro e acompanham o punho; não há animação individual dos dedos.

A [FAQ oficial da Adobe](https://helpx.adobe.com/creative-cloud/faq/mixamo-faq.html) permite incorporar personagens e animações Mixamo em jogos pessoais e comerciais sem royalties. Este asset segue os termos do Mixamo/Adobe, **não a licença CC0** dos arquivos do explorador anterior.

## Conversão reproduzível

[build-mixamo-character.py](../../scripts/build-mixamo-character.py) usa o Python interno do Blender para importar o FBX, corrigir eixos e escala, preservar normais e pesos e gerar:

- [mixamo-neutral.mesh](./mixamo-neutral.mesh): formato interno `VALEXP01`, com pivôs de repouso, posições, normais, UVs zeradas, até quatro influências por vértice e índices de 16 bits;
- [mixamo-neutral.idle](./mixamo-neutral.idle): formato `VALIDL01`, com contagem de articulações/quadros, FPS e posições/rotações relativas à pose de referência;
- [mixamo-neutral.json](./mixamo-neutral.json): identificação da origem, contagens, duração e pivôs;
- [ExplorerRig.hpp](../../src/game/ExplorerRig.hpp): dimensões anatômicas compartilhadas pelo animador e pelos testes.

Exemplo no PowerShell, para quem tem Blender instalado:

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.2/blender.exe' --background --factory-startup --python scripts/build-mixamo-character.py -- --source '.tools/assets/Animation Char/Neutral Idle.fbx'
```

A compilação normal usa esses arquivos prontos, incorporados por [EmbedCharacter.cmake](../../cmake/EmbedCharacter.cmake); jogar e compilar não exigem Blender nem o FBX original.

## Clipes adicionais

Os seis FBX de animação em [Animation Char](../../.tools/assets/Animation%20Char/) contêm apenas o esqueleto, compatível com a malha neutra. [build-mixamo-animations.py](../../scripts/build-mixamo-animations.py) valida os pivôs, converte os eixos e gera [mixamo-motions.anim](./mixamo-motions.anim) e [mixamo-motions.json](./mixamo-motions.json), com hashes, duração, distância do ciclo e eventos do pulo.

| Origem | Quadros / FPS | Reprodução |
| --- | --- | --- |
| Neutral Idle | 264 / 30 | Repouso em ciclo |
| Walking | 63 / 60 | Caminhada em ciclo |
| Standard Run | 44 / 60 | Corrida em ciclo |
| Jump | 131 / 60 | Fases ligadas à física, sem repetir no ar |
| Crouch Idle 01 | 401 / 60 | Repouso agachado em ciclo |
| Standing To Crouched | 39 / 60 | Transição ao agachar |
| Crouch To Stand | 155 / 60 | Transição ao levantar |

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.2/blender.exe' --background --factory-startup --python scripts/build-mixamo-animations.py -- --source-dir '.tools/assets/Animation Char'
```

O pacote `VALANM01` contém metadados e posições/rotações de 20 articulações por quadro, sem imagens ou malhas duplicadas. Os clipes mantêm seus FPS de origem; a reprodução interpola os quadros. Caminhada/corrida perdem somente a translação da raiz no plano; preservam os movimentos do corpo. No salto, o deslocamento ascendente da raiz também é removido, pois a trajetória vem da física.

## Animação em execução

[MixamoAnimator.cpp](../../src/game/MixamoAnimator.cpp) interpola os clipes, alinha os ciclos pelo contato do pé direito e ajusta o ritmo à distância percorrida. O pulo entra diretamente na decolagem, acompanha a velocidade vertical e só inicia a recuperação quando o controlador encontra o chão. As transições de agachamento acompanham a postura do controlador, com mistura ao repouso e limites visuais sob tetos. Os clipes de transição param no fim; não repetem como caminhada ou repouso.

A pose é reconstruída com comprimentos fixos. Os pés consultam o terreno e os sólidos, usam apoio durante o contato e liberam o apoio antes de acumular torção em curvas. A cinemática inversa limita o alcance e ajusta o quadril. As rotações dos dedos dos pés também acompanham os clipes; os dedos das mãos permanecem na pose relaxada do modelo.

Não foram fornecidos clipes de natação ou caminhada agachada. [ExplorerAnimator.cpp](../../src/game/ExplorerAnimator.cpp) continua fornecendo a natação e as passadas agachadas, combinadas gradualmente com os clipes disponíveis. [NeutralIdle.cpp](../../src/game/NeutralIdle.cpp) lê o repouso original e calcula a pose procedural de apoio.

[ExplorerModel.cpp](../../src/game/ExplorerModel.cpp) deforma posições e normais por pesos uma vez por quadro, reutilizando o resultado na sombra e na imagem principal. Não há dependência de Blender ou de um importador FBX em execução.

Os testes verificam malha, escala, pesos, normais, índices, interpolação, ciclos sem salto, transições sem repetição, retirada de root motion, curvas/encostas em diferentes FPS, comprimentos dos ossos, pulo sem espera e passagem agachada sob teto. As prévias gráficas incluem os ciclos de locomoção, pulo, agachamento, transições e água.

## Arquivos do explorador anterior

Os assets antigos permanecem nesta pasta como histórico, mas não são incorporados ao executável atual. [build-character.py](../../scripts/build-character.py), [character_outfit.py](../../scripts/character_outfit.py), [referência anterior](./design-reference.png) e [materiais anteriores](./materials-prompt.md) pertencem ao explorador vestido. Sua base é [Universal Base Characters — Quaternius](https://quaternius.com/packs/universalbasecharacters.html); [LICENSE-CC0.txt](./LICENSE-CC0.txt) aplica-se a essa base anterior.
