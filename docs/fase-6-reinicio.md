# Fase 6 — Reinício da Engine

## Decisão de produto

A versão atual cresceu a partir de um jogo de exploração. Embora algumas APIs estejam em `src/engine`, o editor e o runtime ainda se apoiam em `sandbox_support`, que reúne sessão de jogo, personagem, inventário, partidas, viagem e apresentação específica. Essa composição não é a fundação pretendida para uma engine de uso geral.

A Fase 6 inicia uma implementação independente. O projeto anterior é apenas histórico e referência de testes; nenhum sistema de gameplay, cena de demonstração, menu de pausa ou conteúdo de gênero será copiado para a nova Engine. Bibliotecas de terceiros poderão ser avaliadas e usadas por função técnica, com dependências justificadas e licenciadas. “Do zero” significa uma fundação e um produto próprios, sem herdar o jogo-base.

## Critérios globais

- O alvo novo compila sem `src/game`, `sandbox_support`, cenas de demonstração ou assets do protótipo.
- Um projeto novo abre num mundo vazio. A câmera de edição e a grade são ferramentas do editor, não objetos de jogo obrigatórios.
- Não existem menu de pausa, partidas, inventário, personagem, missão ou HUD pré-configurados. Sistemas de jogo são adicionados/configurados pelo autor.
- Cada recurso é independente e reutilizável no editor e no runtime quando aplicável; o runtime não depende da interface do editor.
- Edição, desfazer/refazer, salvar, reabrir e exportar têm contratos testáveis antes de aumentar o escopo.
- Terreno de altura e mundo voxel são sistemas distintos, com geração determinística e alteração durante o jogo persistidas explicitamente.
- Autoria visual, geometria, scripts, lógica e partículas usam documentos e avaliações próprios, sem amarrar todos os sistemas ao modelo de cena do protótipo.

## Arquitetura proposta

```text
Nova Engine
├── Fundação: plataforma, matemática, memória, jobs, eventos, logs, arquivos
├── Projeto e conteúdo: documentos, importadores, banco de assets, dependências
├── Mundo: entidades/componentes, transformações, cenas, streaming e serialização
├── Runtime: ciclo do jogo, entrada, física, áudio e carregamento de sistemas
├── Renderização: backend, render graph, materiais, shaders, iluminação e sombras
├── Sistemas de mundo: geração procedural, terreno editável e chunks voxel
├── Autoria: personagem/animação, lógica visual, scripts, geometria e partículas
└── Editor: workspaces, viewports 3D/2D, hierarquia, inspetores, graphs e código
```

Os limites acima são módulos e contratos, não uma ordem para construir todos de uma vez. A primeira tarefa técnica deve escolher formato de projeto, modelo do mundo, backend gráfico, física e integração de scripts por ADRs curtos e protótipos mensuráveis. Não assumir Raylib, Jolt ou qualquer biblioteca atual como decisão herdada.

## Sequência e critérios por tarefa

| Tarefa | Entrega verificável |
|---|---|
| **F6-T01 — Contrato e fronteira limpa** | ADRs de arquitetura e tecnologia; alvo de build separado; novo executável/editor não linka gameplay antigo; teste cria e abre projeto vazio. |
| **F6-T02 — Fundação e documento de mundo** | Loop de aplicação, entidades/componentes ou alternativa justificada, transformações, cenas vazias, serialização versionada e testes sem conteúdo de jogo. |
| **F6-T03 — Renderização mínima e viewports 3D/2D** | Backend selecionado por protótipo, grid/câmera editor-only, desenho básico e canvas 2D, redimensionamento e diagnóstico de GPU. |
| **F6-T04 — Projeto, assets e importação** | Banco de assets, IDs estáveis, dependências, importação, reimportação, miniaturas, erros recuperáveis e referências relocáveis. |
| **F6-T05 — Editor de mundo** | Hierarquia, seleção, gizmos, inspetor por componente, ferramentas de adicionar/remover, undo/redo e persistência. |
| **F6-T06 — Materiais, shaders e iluminação** | Autoria de materiais e parâmetros, edição/compilação de shader com diagnóstico, luzes, sombras e prévia no renderizador. |
| **F6-T07 — Geração procedural** | Graph determinístico com seed, execução incremental, parâmetros editáveis, cache e regeneração previsível de mundo. |
| **F6-T08 — Terreno editável em runtime** | Elevar, cavar e aplainar com pincéis; atualização de render/colisão em regiões; salvar, reabrir e persistir alterações. |
| **F6-T09 — Mundo voxel** | Chunks, geração, meshing, colisão, materiais e edição em runtime; streaming e salvamento regional. |
| **F6-T10 — Personagens e animação** | Importação/rig, esqueleto, retargeting, timeline/graph de animação e viewport de prévia independente da cena. |
| **F6-T11 — Editor de código e lógica visual** | Arquivos de script, editor com diagnóstico/execução segura, bindings para componentes e graph de fluxo/dados com depuração. |
| **F6-T12 — Geometry Nodes** | Graph de geometria procedural tipado, avaliação/cache, preview e saída editável para malhas/instâncias. |
| **F6-T13 — Partículas** | Editor de emissores e módulos, simulação com limites, prévia, serialização e execução no runtime. |
| **F6-T14 — Integração e primeira distribuição** | Projeto de validação criado do zero, pacote independente, instalação limpa, desempenho/limites registrados e nenhum conteúdo legado na saída. |

## Definição de projeto vazio

Um projeto novo contém somente metadados, uma cena/documento vazio e configurações neutras. O editor mantém câmera, grade, ferramentas e seleção em estado próprio. Um autor escolhe adicionar luzes, câmera de jogo, terreno, voxel, personagem, UI, comportamento ou qualquer outro sistema. Exemplos futuros serão projetos opcionais em pastas separadas, nunca o estado inicial.

## Situação

Fase 6 definida como novo rumo pelo pedido do usuário em 07/12/2026. **F6-T01 — Contrato e fronteira limpa: aguardando validação.** O alvo inicial está em `engine-next/` e produz `build-next/bin/nova_editor.exe`, sem vínculo com o CMake e os sistemas legados. A implementação cria/abre projeto vazio e tem smoke run. O executável `Editor.exe` da raiz continua sendo da base suspensa e não representa a nova Engine.

**F6-T01 concluída e aprovada pelo usuário:** configure e build Release do alvo independente concluídos com Clang 23.1.5/Ninja. CTest `nova_project_empty_roundtrip` passou; CLI criou e reabriu um projeto com zero entidades; smoke gráfico de 3 quadros passou com SDL dummy. Decisões e limites: [ADR F6-T01](adr-f6-t01-fronteira-e-tecnologia.md).

**F6-T02 concluída e aprovada ao avançar para a tarefa seguinte.** O projeto tem entidades com IDs persistentes, Transform intrínseco (posição, quaternion e escala), documento JSON `NovaWorld` v2, validação estrita e gravação por substituição atômica. Projetos vazios da T01 continuam legíveis. Build Release e os dois testes CTest passaram. Modelo e decisões: [ADR F6-T02](adr-f6-t02-modelo-mundo.md).

**F6-T03 concluída e aprovada pelo usuário ao avançar.** O novo editor usa SDL_GPU e backend oficial SDL_GPU do Dear ImGui, com layout acoplável, abas de Visão 3D e Editor 2D, câmera orbital/pan/zoom, canvas 1280×720 com pan/zoom e diagnóstico do backend. O grid e o canvas são overlays de edição, não entidades serializadas. Build Release e 2/2 CTests passaram; smoke gráfico passou no driver automático, Direct3D 12 e Vulkan. A inspeção de janela final não foi concluída porque outro aplicativo permaneceu em primeiro plano; uma captura anterior confirmou painéis dockable e ambas as abas. A viewport ainda não desenha geometria do documento nem tem depth buffer/render graph de cena — isso fica para T05/T06. Ver [ADR F6-T03](adr-f6-t03-renderizador-viewports.md).

**F6-T04 concluída e aprovada ao avançar.** `Nova.project` agora cria também `Assets/` e `.nova/AssetCatalog.json`. O catálogo atribui GUID v4, guarda caminho relativo/tipo/tamanho e fingerprint de conteúdo, detecta assets ausentes ou editados, trata colisão de nomes e reimporta para o mesmo caminho/GUID com substituição protegida por backup. O painel Assets inclui busca, miniatura de categoria e estado. Build Release, 3/3 CTests, smoke gráfico de 12 quadros e `git diff --check` passaram. Os formatos são classificados por extensão e copiados como arquivos: ainda não há decoder GLB/imagem/áudio nem preview do conteúdo. ADR: [F6-T04](adr-f6-t04-assets-importacao.md).

**F6-T05 concluída ao avançar para a tarefa seguinte.** O painel Mundo adiciona e exclui entidades, mostra hierarquia e seleção. Clique em um marcador na viewport ou selecione na lista. Propriedades edita nome, estado ativo, posição, escala e quaternion; Ctrl+Z/Ctrl+Y desfazem/refazem snapshots (limite de 100), Ctrl+S salva; Delete remove a entidade selecionada. O gizmo tem eixos X/Y/Z para mover, girar ou escalar; escolha a ferramenta pelos botões ou W/R/S. Uma operação de arraste forma uma única entrada de histórico. As entidades continuam sem malhas/componentes de renderização: são marcadores desenhados no overlay; o gizmo também é overlay. Apenas Transform e estado ativo existem nesta fundação. ADR: [F6-T05](adr-f6-t05-editor-de-mundo.md).

**F6-T06 — Materiais, shaders e iluminação aprovada pelo usuário ao avançar.** Materiais versionados do projeto têm GUID, cor base, metalicidade, rugosidade e emissão; podem ser atribuídos às entidades, editados e persistidos. A cena guarda luz ambiente/direcional com cor, intensidade e direção. A viewport exibe entidades como esferas de prévia influenciadas por material/luz e uma sombra aproximada no plano da grade. Painel Shaders edita HLSL e usa DXC configurável para gerar DXIL e SPIR-V, exibindo diagnósticos reais. O documento atual de mundo v4 mantém leitura compatível de v2/v3. Build Release, cinco CTests (incluindo compilar shader válido e rejeitar HLSL inválido), smoke gráfico de 12 quadros e `git diff --check` passaram. Limites aceitos para esta base: a viewport ainda não renderiza malhas reais; esfera e sombra são desenho aproximado da UI, não uma pipeline 3D/shadow map; os shaders compilados ainda não são usados pelo renderer. ADR: [F6-T06](adr-f6-t06-materiais-iluminacao.md).

**F6-T07 — Geração procedural: décima fatia implementada, aguardando validação.** O operador Poisson opcional aplica distância mínima em metros por rejeição determinística e aceleração de grade espacial; combinado com Densidade e Deslocar, as oito rotas são persistidas no graph v7. Graphs v1–v6 continuam legíveis. Testes cobrem espaçamento par a par, repetibilidade e migrações; build Release, 6/6 CTests, smoke de 12 quadros e `git diff --check` passaram. O filtro usa um número finito de candidatos: valores altos de distância podem resultar em poucas entidades. Conexões livres, ruído e execução incremental seguem pendentes. ADR: [F6-T07](adr-f6-t07-geracao-procedural.md).
