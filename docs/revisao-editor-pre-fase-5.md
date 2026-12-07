# Revisão do editor e proposta para a Fase 5

**Data:** 06/12/2026  
**Base examinada:** versão 0.50.0, fontes em `src/editor` e `src/engine`, plano de tarefas e testes disponíveis.  
**Estado:** O usuário corrigiu o escopo da F5-T01 para criação 100% autoral e independente do jogo de demonstração; implementação em execução. Demais tarefas permanecem planejadas em [tarefas.md](tarefas.md#fase-5--ferramentas-visuais-do-editor).

## Direção do projeto

A meta do projeto é uma engine que possa servir a desenvolvedores de diferentes gêneros. O estado atual ainda é um protótipo 3D para cenas de exploração, construído em torno de personagem, câmera, inventário, coleta, interação e troca de cenas. O próximo ciclo deve melhorar as ferramentas de autoria usadas hoje e, em paralelo, evitar que os conceitos centrais da engine dependam dessas mecânicas específicas.

Unity, Unreal e Godot são referências para capacidades de engine e cobertura de fluxos de produção. Para a organização e aparência do editor, Blender é a referência principal definida pelo usuário. Isso significa evoluir viewport, Outliner, propriedades, navegador de recursos, workspaces, painéis e atalhos com padrões familiares do Blender, sem copiar seus recursos ou sua interface inteira.

## O que já existe no editor

| Área | Ferramentas presentes | Limite observado |
|---|---|---|
| Projeto e cena | Criar/abrir/salvar projetos e cenas, mapa de cenas, hierarquia com pais, grupos, seleção múltipla, ocultar/bloquear, desfazer/refazer, recuperação e busca de comandos. | Organização geral ainda usa três espaços de trabalho fixos e painéis em posições calculadas pelo editor. Não há áreas livremente acopláveis, editores criados pelo usuário ou workspace por gênero. |
| Viewport e objetos | Câmera de navegação inspirada no Blender, perspectivas ortográficas, selecionar, mover, girar, escalar, primitivas e importação de modelos, duplicação, parenting e prefabs. | Ferramentas de alinhamento, encaixe, distribuição, edição em lote e organização de grandes cenas são limitadas. O viewport é principalmente 3D. |
| Recursos | Navegador de arquivos do projeto, modelos, texturas, áudio, cenas, prefabs, materiais, diagnóstico, reparo e caminhos portáveis. Integração de ida e volta com Blender para cenas. | A autoria ainda depende de controles de propriedades; falta uma experiência consistente de arrastar vários tipos de recursos para a cena, prévias mais completas e organização visual de cenas grandes. |
| Materiais | Cor base, textura, repetição, rugosidade, metalicidade, mapas normal/ORM, atribuição por slot, ajustes locais ou compartilhados e prévia de superfície. | Sem editor de nós/shaders, camadas de material, biblioteca de superfícies com miniaturas ou controle visual de UV além de repetição. O modelo de renderização permanece enxuto. |
| Interface do jogo | Elementos de texto e painéis, ancoragem, deslocamento, tamanho, cor, ordem, vínculos de dados e atalhos. Editor 2D permite arrastar elementos e prévia em 16:9 ou 4:3. Cores do tema, escala e rotulagem/ordem das seis ações do menu são editáveis. | Não há composição visual completa das telas de menu e inventário, botões/widgets arbitrários, imagens, fontes e estados de interação. A prévia não cobre resoluções, proporções, escalas e dispositivos de forma ampla. Inventário e menu ainda têm estrutura funcional fixa. |
| Iluminação e sombras | Luz direcional do sol e ambiente, luzes pontuais em objetos, visualização de sombras no viewport, resolução/cobertura/força/bias e estatísticas do passe. | A direção do sol é fixa no runtime apesar do texto do painel falar dela. Sombras são apenas da luz direcional. Luzes pontuais não projetam sombras. Falta controlar a luz diretamente na cena e avaliar impacto visual sem navegar em campos. Não há céu HDRI, probes, volumetria ou sistema de pós-processamento. |
| Terreno | Uma grade de alturas por cena, até 128 células por eixo, pincéis de elevar, abaixar, suavizar e pintar cor por vértice, indicação do pincel, cancelamento e undo por gesto; colisão integrada. | Sem camadas de textura, pincéis de nivelar/achatar, rampa, ruído, erosão, carimbo, importação de heightmap, vegetação ou divisão em tiles. É um terreno por cena e os limites da grade/resolução precisam ser considerados desde a criação. |
| Água e ambiente | Uma superfície retangular de água, nível, tamanho, cor rasa/profunda, opacidade, ondas/espuma e parâmetros básicos de natação; modelos de árvore/rocha para inserir. | Água é principalmente uma superfície visual e um volume simples de movimento, sem rio por spline, múltiplas áreas de água, margem gerada, submersão e efeitos de profundidade. Ambiente natural não tem pincel de vegetação, biomas, grama ou distribuição por regras. |
| Personagem e animação | Importação GLB com clips, prévia, proporção/altura, animação no runtime e configurações do controlador. | Não há rigging, retargeting, editor de máquina de estados, mistura visual de animações ou ferramentas de inspeção de pose. O sistema atual se concentra em um personagem controlável. |
| Física e comportamento | Caixas orientadas, malha estática, gatilhos, filtros, corpos dinâmicos, massa, gravidade, atrito, restituição, debug e regras de eventos com estado, item exigido e ações. | Sem juntas, corpos articulados, ragdoll, forças configuráveis no editor, navegação/IA, partículas e editor de lógica em nós. As regras atuais não substituem um sistema geral de gameplay para diferentes gêneros. |
| Áudio | WAV, sons por cena e por objeto, grupos de volume, alcance espacial, cues e validação. | Sem edição de waveform, mixer visual completo, eventos/parameterização ou trilhas/música em camadas. |
| Teste e distribuição | Teste dentro do editor, menu de saves, inspeção de desempenho, verificações do projeto e exportação para Windows. | A F4-T03 ainda registrou pausas de aproximadamente 140–160 ms durante uma transição no runtime exportado. A distribuição e o runtime são focados em Windows; ainda falta validar novos tipos de jogo e outros sistemas operacionais. |

## Diagnóstico

A base já guarda muitos dados e tem suporte real para editar cenas. O gargalo para o usuário é encontrar e operar as ferramentas com confiança. Áreas importantes se abrem como longos formulários no inspetor. Interface, iluminação, água e terreno têm controles isolados, mas pouco espaço de autoria visual para compor e comparar resultados. Em vários subsistemas, o runtime implementa um limite explícito — uma superfície de água, um terreno, até 16 luzes pontuais, seis ações fixas do menu — que condiciona também o que o editor consegue oferecer.

O editor já tem alguns fundamentos visuais semelhantes ao Blender, como viewport, hierarquia, propriedades, navegador inferior, abas no inspetor e workspaces. A estrutura, porém, permanece rígida: `EditorLayout` calcula retângulos para um conjunto fixo de regiões, com três workspaces nomeados Cena, Materiais e Teste. Isso é uma primeira aproximação, não um editor de produção configurável.

A prioridade não deve ser acrescentar sliders isolados. Para cada área, a ferramenta precisa apresentar uma prévia no contexto da cena ou da tela do jogo, operações não destrutivas quando possível, desfazer/recuperar, controles claros e um caminho de teste que confirme o resultado no runtime. O formato dos documentos e o renderer também precisam evoluir junto com o painel quando seus limites forem insuficientes.

## Proposta de tarefas para a Fase 5

Proposta ainda não aprovada para execução. Os identificadores F5-T01 a F5-T08 ficam registrados e não serão renumerados se a ordem mudar. Trabalhar em uma tarefa por vez.

| Tarefa proposta | Entrega e critério de aceite |
|---|---|
| **F5-T01 — Editor visual de interface do jogo** | Criar telas novas do zero com elementos independentes do protótipo, configuração visual e ações explícitas por botão/slot. Aceite: criar, salvar/reabrir, exportar e usar uma interface própria sem depender das telas fixas da demonstração. |
| **F5-T02 — Iluminação e sombras no viewport** | Tornar a direção/posição do sol editável visualmente, mostrar gizmos e limites de cobertura, melhorar diagnóstico de sombras e a prévia ao vivo. Aceite: mover a luz na viewport, ver a mudança imediatamente e testar as configurações no jogo exportado, com aviso de custo/qualidade. |
| **F5-T03 — Ferramentas de escultura do terreno** | Acrescentar operações de nivelar, achatar, rampa e ruído, além de melhorar configuração da grade e feedback do pincel. Aceite: esculpir um percurso com controle de intensidade, desfazer/refazer e validar colisão/sombras sem degradação do documento. |
| **F5-T04 — Camadas de superfície do terreno** | Projetar e implementar pintura por camadas de materiais/texturas, com mistura e prévia, preservando terreno e projetos existentes. Aceite: compor grama/terra/rocha/areia numa mesma malha, salvar/reabrir e exportar sem depender de caminhos externos. |
| **F5-T05 — Água e ambiente natural** | Melhorar a autoria visual de margens e água; permitir distribuição controlada de vegetação/modelos e prévia dos efeitos ambientais. Aceite: a aparência, colocação, colisão e navegação correspondem entre editor e runtime. Definir limites de múltiplos corpos d'água antes de ampliar o formato. |
| **F5-T06 — Fluxo Blender de objetos e recursos** | Aproximar a edição cotidiana do Blender: drag-and-drop consistente, miniaturas, busca, favoritos/coleções, alinhamento/encaixe e operações em lote, integrados ao Outliner e viewport. Aceite: montar e reorganizar uma cena de teste sem percorrer repetidamente menus e campos do inspetor. |
| **F5-T07 — Materiais e aparência da cena** | Ampliar prévias e edição de superfícies, visualização de mapas/canais e biblioteca com miniaturas. Fazer uma avaliação do caminho de renderização antes de prometer um editor de nós. Aceite: localizar, atribuir, ajustar, comparar e exportar materiais com resultados consistentes. |
| **F5-T08 — Revisão integrada do editor** | Repetir fluxos completos de interface, luz, terreno, água, materiais e organização de cenas; corrigir inconsistências; registrar testes e limites. Não encerrar a versão 1.0 automaticamente. |

## Fora do escopo imediato, mas necessário para atender vários gêneros

Uma interface melhor não transforma sozinha o protótipo atual numa engine capaz de criar qualquer tipo de jogo. As próximas fases de arquitetura deverão decidir e desenvolver, em incrementos, suporte 2D/sprites, câmeras e controles configuráveis, animação como sistema geral, gameplay em nós ou scripts, UI mais ampla, partículas, navegação/IA, cenas e recursos escaláveis e alvos de distribuição adicionais. A fase de ferramentas de autoria pode preparar esses limites, mas não deve anunciar essas capacidades como existentes.

## Sequência recomendada

Começar por **F5-T01, interface visual do jogo**, porque é uma das lacunas mais visíveis e pede a integração direta entre dados, viewport 2D, entrada e runtime. Em seguida, atacar **F5-T02, iluminação**, e **F5-T03, terreno**. Definir primeiro o comportamento que o autor precisa e verificar o formato/runtime associado, depois desenhar os controles do editor. Água, recursos e materiais seguem na mesma fase, com revisão integrada ao final.
