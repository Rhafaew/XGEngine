# Revisão geral do Editor e da Engine — antes da Etapa E

**Data:** 19/11/2026. **Base:** 0.45.0, T01–T23. **Natureza:** revisão técnica, ensaios e planejamento; nenhuma implementação de produto nesta entrega.

**Atualização posterior:** as correções autorizadas desta revisão estão descritas na [consolidação 0.46.0](consolidacao-pre-etapa-e.md). O conteúdo abaixo preserva o diagnóstico e os resultados da base 0.45.0.

A engine já permite construir, editar, testar e distribuir pequenos ambientes 3D com física, personagens, áudio, interações, inventário, partidas e interface configurável. A separação entre autoria e simulação, os IDs dos objetos e os testes existentes são bases úteis para continuar. Ainda recomendo uma consolidação de confiabilidade antes de iniciar a T24. Os problemas mais importantes estão nas fronteiras entre sistemas: recursos e caminhos, cópias de cenas, reinício da sessão e diagnóstico.

“Profissional” precisa significar, nesta primeira versão, operações previsíveis, dados preservados, erros compreensíveis, desempenho medido e um projeto distribuído que funcione fora do ambiente de desenvolvimento. O objetivo continua sendo uma engine pequena de exploração 3D, conforme o [plano](tarefas.md), sem impor missões ou metas de coleta.

## O que foi verificado

- Leitura das implementações centrais de projeto/cena, persistência/recuperação, catálogo/importadores, hierarquia/prefabs, renderização/terreno, física/personagem, áudio, comportamentos, viagens, inventário, progresso e interface; revisão dos scripts de build/exportação e da ponte Blender.
- Suíte atual executada novamente: **912 verificações, 37 grupos, todos aprovados**, incluindo **174 fluxos do editor/runtime**. Tempo desta execução: **170,42 s**. Esse tempo inclui testes de arquivos, GPU, janelas e dispositivos; não é uma medida do FPS do jogo. [Log](../.cache/revisao-geral-045/ctest.log).
- **Nove ensaios adicionais** fora da suíte, usando as funções reais da aplicação e somente arquivos próprios da revisão: Unicode, cópia portátil, gatilho inicial em Novo jogo, diagnóstico de dependências, junção de áudio, pressão de vozes, versões JSON inválidas, biblioteca acima do limite e custo da listagem/cópia de documentos. [Código](../.cache/revisao-geral-045/ReviewProbe.cpp), [execução confirmatória completa](../.cache/revisao-geral-045/probes-confirmed.log).
- Medição adicional de três rodadas do custo de listar saves e copiar o documento. [Código](../.cache/revisao-geral-045/BenchmarkProbe.cpp), [resultados](../.cache/revisao-geral-045/benchmark.log).
- Conferência das capturas já produzidas na T23 e correspondência dos hashes dos três executáveis publicados com a compilação atual. Inspeção das dependências DLL do runtime: bibliotecas do Windows/UCRT; nenhuma DLL do compilador apareceu na lista de imports examinada. Isso não substitui uma instalação limpa.

Os ensaios adicionais demonstram lacunas de cobertura: a suíte passar não garante os casos abaixo. Eles não foram incorporados à contagem de 912 nem apresentados como regressões já corrigidas. O primeiro fixture de dependências tinha clips de personagem incompletos; o fixture foi corrigido e a execução confirmatória dos nove cenários terminou sem erros internos do instrumento.

Não houve nesta revisão teste humano de naturalidade das animações ou audição, interação manual com a janela do usuário, execução real do Blender, instalação limpa nem teste em outra GPU. Não foi encontrado um Blender portátil na pasta de ferramentas consultada. A validação existente da ponte por testes simulados continua distinta de uma exportação real no programa.

## Achados por prioridade

**Alta:** prejudica um fluxo suportado ou deixa a partida/cópia inutilizável. **Média:** compromete consistência, robustez ou resposta da aplicação. **Baixa:** caso excepcional ou documentação. “Por código” e “risco” não significam reprodução de uma falha na máquina do usuário.

| ID | Prioridade | Evidência | Achado | Encaminhamento |
|---|---|---|---|---|
| R01 | Alta | Reproduzido; pendência da revisão C | PNG válido falha em caminhos Unicode, inclusive `Ação`. | Infraestrutura de leitura; T11/T13. |
| R02 | Alta | Reproduzido; novo | Salvar como portátil não copia personagem e áudio. | Persistência/cópia de recursos; T04/T11/T13/T18. |
| R03 | Alta | Reproduzido; novo | Novo jogo consome um gatilho inicial de uso único e perde a troca de cena solicitada. | Inicialização da sessão; T19/T20/T22. |
| R04 | Média | Reproduzido; pendência da revisão C | Importar áudio escreve fora da raiz do projeto por uma junção. | Importação/publicação; T18. |
| R05 | Média | Reproduzido; pendência da revisão C | Biblioteca informa zero ausentes com textura, personagem e áudio ausentes. | Catálogo de dependências; T01/T11/T13/T18. |
| R06 | Média | Reproduzido; pendência da revisão C | Loops distantes e inaudíveis eliminam uma fonte próxima. | Política de vozes; T18. |
| R07 | Média | Reproduzido; novo | Versões JSON fracionárias ou fora do intervalo inteiro são aceitas por conversão. | Validação de formatos; T26. |
| R08 | Média | Medido | Abrir o menu valida todos os saves de forma síncrona, produzindo pausas perceptíveis. | Biblioteca de partidas; T22/T25. |
| R09 | Baixa | Reproduzido; caso de recuperação | Com 129 arquivos de save, a lista falha e o usuário não consegue excluir pela interface. | Listagem resiliente; T22. |
| R10 | Média | Comportamento identificado por código | Perder o foco encerra Testar no editor; runtime pausa. | Política de foco/pausa; T04/T22. |
| R11 | Média | Risco no fluxo de falha, por código | Publicação dos executáveis pode ficar parcial se uma cópia intermediária falhar. | Build/publicação; entrada da T24. |
| R12 | Baixa | Confirmado e corrigido nesta documentação | T22 constava aprovada no registro e aguardando validação na tabela. | Consistência do acompanhamento. |

### R01 — Leitura Unicode de recursos

Copiei os mesmos bytes de PNG para um caminho ASCII, outro com `Ação/textura.png` e outro com caracteres CJK. O ASCII foi aceito; os outros falharam em “Não foi possível decodificar a textura PNG”. A pré-validação por stream consegue ler o arquivo, mas [validateTextureImage](../src/engine/SceneMaterials.cpp) passa uma string UTF-8 ao carregador de arquivos do raylib. O mesmo tipo de chamada existe nos carregamentos de modelos e personagens, que precisam entrar na correção e nos testes; a reprodução direta desta revisão foi de PNG.

**Proposta:** uma rota de leitura de recursos da engine, com caminho nativo consistente no Windows e decodificação em memória ou callbacks comuns. Instalar essa infraestrutura em editor, runtime, CLI e testes. Preservar os limites de arquivos e os validadores específicos de cada formato.

**Aceite:** importar, abrir, testar e exportar o mesmo projeto em pastas com espaços, acentos e caracteres fora da página de códigos local. Conferir PNG, GLB estático e personagem. Esta pendência da [revisão C](revisao-etapa-c.md) ainda está presente.

### R02 — Cópia portátil incompleta em Salvar como

O ensaio usa uma cena avulsa com GLBs, áudio WAV e personagem GLB válidos. [saveDocuments](../src/editor/EditorPersistence.cpp), no ramo `portable`, copia os modelos estáticos e texturas, mas deixa personagem e áudio apontando para a origem. Depois de renomear somente a pasta original do ensaio, o WAV fica ausente e a inspeção do personagem falha.

O problema é da **cópia portátil da cena**, especialmente no modo avulso. A exportação de projeto tem outro caminho, que já usa as funções de cópia desses recursos; não se deve concluir que toda exportação atual perde áudio/personagem. Em Salvar como dentro do mesmo projeto, recursos compartilhados na raiz podem continuar acessíveis, o que mascara o problema.

**Proposta:** coletor único de dependências e política explícita de cópia/compartilhamento. A operação portátil deve copiar todos os recursos de execução, remapear referências, validar a cópia preparada e publicá-la em conjunto. Referências de autoria do Blender podem permanecer como fonte, conforme o contrato atual.

**Aceite:** mover apenas a cópia e seus recursos para outra pasta e retirar a origem do ensaio; personagem, áudio, materiais e modelos continuam funcionando. Testar falhas de cópia sem substituir a versão anterior.

### R03 — Novo jogo perde a transição de um gatilho inicial

Criei um gatilho em torno do início do jogador, com evento Entrar, uso único e ação Trocar cena. A inicialização normal produziu uma solicitação de viagem. Depois de [SceneProgress::newGame](../src/game/SceneProgress.cpp), a cena permaneceu Praia, sem solicitação pendente, enquanto o gatilho já estava marcado como usado.

O reinício cria uma sessão temporária, executa seus eventos iniciais e extrai uma visita. A restauração dessa visita usa a política correta para **retomar um save** — não repetir entradas —, mas a solicitação de viagem da sessão temporária não faz parte do estado transferido. O gatilho de uso único fica consumido.

**Proposta:** separar claramente criação de uma sessão nova e restauração de progresso. Novo jogo deve usar o caminho normal de inicialização e entregar seus eventos ao consumidor; restauração deve preservar a proteção contra repetição.

**Aceite:** iniciar/continuar um jogo novo dentro desse portal funciona da mesma forma que reiniciar por Novo jogo; carregar uma partida existente não repete o gatilho. Acrescentar regressões para ambos os fluxos.

### R04 — Destino da importação de áudio

Uma junção `Assets/Audio` apontou para outra pasta pertencente ao ensaio, fora daquele projeto. [importAudio](../src/engine/SceneAudio.cpp) gravou o WAV no destino; a verificação de produção `pathInside(resultado, projeto)` devolveu falso. Não houve escrita fora da área da revisão.

**Proposta:** aplicar aos sons a conferência de destino resolvido, trava e publicação usadas nos importadores mais protegidos. Conferir antes de criar/copiar e novamente na publicação. Manter a política comum para modelos, personagens e texturas.

**Aceite:** destino redirecionado para fora é recusado sem criar recursos/temporários externos; importações normais ou concorrentes mantêm reutilização por conteúdo e integridade.

### R05 — Diagnóstico de dependências incompleto

Uma cena com modelo estático presente e três dependências ausentes — PNG, personagem GLB e WAV — apareceu com **um recurso, zero ausentes e erro vazio** em [ProjectBrowser::details](../src/editor/ProjectBrowser.cpp). O contador percorre somente os modelos estáticos.

**Proposta:** um relatório de dependências com tipo, objeto/propriedade de origem, caminho, identidade e situação. Catálogo, Salvar como, pré-validação, exportação e futura relocalização devem consumir esse mesmo relatório. Mostrar todos os problemas relevantes antes de Testar/Exportar, com seleção do objeto ou recurso correspondente.

**Aceite:** os três ausentes aparecem e podem ser localizados pelo usuário; referências repetidas têm regra de contagem clara. Nenhuma referência é removida automaticamente.

### R06 — Vozes de áudio sem prioridade por audibilidade

Uma fonte próxima produziu amostra aproximada de **0,123744**. Após acrescentar 32 loops a cerca de 1.000 metros, a saída passou a **zero**, com 32 vozes ativas. [AudioMixer::play](../src/engine/SceneAudio.cpp) substitui vozes pela política atual, sem considerar se as novas fontes são audíveis. A [sessão](../src/game/SceneSession.cpp) mantém o ID da voz que foi substituída.

O teto de 32 vozes é um limite documentado; o problema prático é permitir que fontes inaudíveis eliminem permanentemente sons úteis.

**Proposta:** fontes lógicas independentes das vozes físicas, prioridade para audibilidade e ações do jogador e reativação de fontes virtualizadas. Definir a continuidade do cursor de loops sem voz física. Conservar leitura/decodificação fora da thread de áudio.

**Aceite:** o som próximo permanece audível sob pressão de fontes distantes; aproximar-se de outra fonte a torna audível sem reiniciar a cena. Exercitar eventos, passos, pausa e viagens.

### R07 — Validação do número de versão

[SceneDocument::load](../src/engine/SceneDocument.cpp) converte o número com `get<int>()` antes de conferir o intervalo. Os ensaios aceitaram **16,75** e **4.294.967.299** como versões de cena. A primeira é truncada; a segunda pode se converter em um valor pequeno aceito.

**Proposta:** conferir tipo e intervalo no valor JSON original antes de converter. Auditar os demais números versionados, enums, canais e contagens pelo mesmo critério. A validação mais estrita introduzida na interface da T23 pode servir de referência, mas o contrato precisa ser comum.

**Aceite:** versões fracionárias, inteiros excessivos e valores negativos são recusados com orientação de compatibilidade; o original permanece intacto. Regravar um arquivo incompatível não deve se tornar possível por conversão numérica.

### R08 — Listar partidas bloqueia o menu

[SceneProgress::open](../src/game/SceneProgress.cpp) atualiza a biblioteca mesmo para abrir a pausa principal. [ProjectSaveLibrary::list](../src/game/ProjectProgress.cpp) lê, interpreta e valida integralmente cada save, incluindo estados de mundo e grafos da cena.

Com **128 saves e uma área de 2.004 objetos**, três rodadas mediram **500,738 / 519,389 / 682,335 ms**, mediana **519,389 ms**. Execuções do conjunto de ensaios mediram aproximadamente **748 ms** e **1.198 ms**. São medições locais sujeitas à carga da máquina, não metas universais nem medições de FPS. O bloqueio decorre de fazer essa operação síncrona ao abrir o menu.

**Proposta:** listar metadados limitados e armazenar um índice reconstruível; validar o conteúdo completo ao carregar. Usar cache por revisão de arquivo e atualização incremental, sem enfraquecer a validação do carregamento. A pausa básica deve abrir sem examinar todas as partidas.

**Aceite:** em uma biblioteca de referência cheia, a pausa aparece no quadro seguinte; a lista mantém navegação responsiva, informa progresso quando necessário e isola um arquivo inválido dos demais. Definir um orçamento medido para a lista na T25.

### R09 — Biblioteca excedida impede a própria exclusão

O aplicativo limita novas partidas a 128. Acrescentei **129 arquivos com IDs de slot válidos** à biblioteca do ensaio, simulando cópias restauradas externamente; os arquivos tinham conteúdo inválido. A listagem lançou “remova partidas antigas”, mas o menu ficou com zero entradas. A interface não oferece os arquivos que precisam ser removidos. O caso exige alteração/restauração externa; a criação normal já respeita o limite.

**Proposta:** limitar a criação, mantendo consulta e exclusão disponíveis quando a pasta estiver acima do limite. Listagem paginada/limitada com aviso explícito, sem carregar todo o conteúdo nem apagar arquivos automaticamente.

**Aceite:** arquivos excedentes ou inválidos podem ser vistos e excluídos pela interface, com as confirmações existentes; a sessão atual e outros saves permanecem preservados.

### R10 — Perda de foco descarta a sessão de teste

Por leitura de [EditorApp::viewport](../src/editor/EditorApp.cpp), perder o foco chama `stop()`, que limpa sessão, inventário e viagens em memória. No [runtime](../src/game/SceneGame.cpp), a perda de foco abre a pausa. Isso dificulta consultar instruções, ajustar ferramentas ou alternar aplicações durante um teste longo. Esta revisão não provocou troca de foco na janela do usuário.

**Proposta:** perda de foco pausa o teste, libera o cursor e suspende o áudio; voltar exige retomada explícita. Parar continua sendo um comando separado. Cancelamento de gizmos/pincéis ao perder foco deve continuar preservado.

**Aceite:** alternar aplicações mantém a sessão e não produz movimento ou salto ao voltar; Parar restaura a autoria. Tratar o fechamento do editor e a pausa como fluxos distintos.

### R11 — Publicação dos executáveis não é uma operação única

Por leitura de [build.ps1](../scripts/build.ps1), a publicação copia primeiro o jogo, depois o editor e por último o runtime. Se a cópia do editor falhar porque está aberto, por exemplo, o jogo pode ter sido atualizado enquanto editor/runtime permanecem anteriores. Não provoquei bloqueio nos executáveis do usuário.

**Proposta:** preparar os três resultados, verificar possibilidade de publicação e usar estágio/rollback do conjunto ou versões internas com um apontador para a publicação ativa. Conferir versão, formatos suportados e hash do runtime antes de exportar. Preservar uma única entrada pública para cada executável, conforme a preferência do usuário.

**Aceite:** falhar em qualquer publicação mantém um conjunto coerente anterior e informa o motivo. Não encerrar processos do usuário nem criar executáveis alternativos para contornar arquivos abertos.

### R12 — Registro e documentação

A tabela principal ainda marcava T22 Aguardando validação, apesar de o registro e o avanço para a T23 já indicarem aprovação. A tabela foi alinhada durante esta revisão. A T23 continua Aguardando validação; o pedido de revisão não foi tratado como aprovação automática.

O guia atual acumula seções de várias versões, com descrições históricas de formatos e interfaces. Recomendo uma entrada atual de início rápido e uma matriz única de compatibilidade, deixando o histórico claramente separado. O [README](../README.md) também precisa de uma introdução mais curta quando o guia for reorganizado na T26.

## Cobertura funcional e evolução recomendada

| Área | Base atual | Prioridade de evolução |
|---|---|---|
| T01–T03 — Recursos e inserção | Catálogo, busca, importação por conteúdo, IDs e arraste/apoio. | Resolver R01/R04/R05; dependências/relocalização e miniaturas 3D com geração limitada/cacheada. |
| T04–T06 — Uso diário e dados | Abas/painéis, layout/janela, projetos recentes, conflitos e recuperação. | Resolver R02/R10/R12; busca de propriedades, estados de operações demoradas e fluxo de erro com ação de correção. |
| T07–T09 — Objetos | Seleção múltipla, hierarquia, componentes, restrições e histórico. | Comandos de edição comuns, uma transação por gesto e orçamento do histórico por bytes; manter proteção contra ciclos/cisalhamento. |
| T10 — Prefabs | IDs, origem/revisão, ajustes locais, atualização/restauração/publicação. | Prévia das diferenças antes de publicar, dependências ausentes e relocalização controlada. Preservar a distinção entre desfazer a cena e alterar o recurso externo. |
| T11–T12 — Aparência | Materiais, PNG, parâmetros de superfície, iluminação e sombra do sol compartilhados. | Primeiro recursos confiáveis; depois direção de arte, predefinições de luz e pipeline de cor/exposição. Normal/ORM e PBR mais completo podem evoluir com referências visuais e testes. |
| T13 — Personagem | Recurso GLB, seis estados, prévia, ritmos, transições e apoio dos pés. | Fechar R01 e validar fluxo real Blender. Revisão humana de curvas/viradas/encostas e clips dedicados onde hoje há adaptação procedural. |
| T14–T15 — Física | Jolt, formas reais, personagem, degraus, rampas, corpos, filtros e gatilhos. | Manter testes por taxa de quadros; ampliar diagnóstico visual e mensagens. Corpos cinemáticos/juntas são um incremento separado para portas e plataformas móveis. |
| T16–T17 — Mundo | Terreno de alturas editável, pintura, água/margem/natação e ambiente exportável. | Medir pincel, reconstrução de malha/colisão e desenho. Atualizações por região, texturas por camada e LOD vêm conforme o perfil demonstrar necessidade. |
| T18 — Áudio | Recursos WAV, fontes, ações/superfícies, pausa e volume. | R04/R06; categorias de volume e preferência persistente, variação de passos e contatos de animação. Avaliação auditiva continua necessária. |
| T19–T20 — Regras e áreas | Eventos tipados, ações limitadas, pontos de entrada, viagens e exportação do fechamento conectado. | R03; estado de carregamento, cancelamento/erro e identidade estável de cena para renomeações com referências atualizadas. |
| T21–T22 — Inventário e partidas | 16 slots, coleta por cena, partidas independentes, exclusão e restauração do mundo. | R03/R08/R09; identificação amigável de saves, metadados, compatibilidade explícita e migração controlada. |
| T23 — Interface | Tema, HUD ancorado, dados, menus e teclado/mouse compartilhados. | Busca e perfis reutilizáveis de interface, prévia de resoluções e melhor navegação de abas estreitas. Canvas 2D, imagens e botões adicionais são extensões posteriores. |

## Melhorias estruturais com maior retorno

### 1. Serviço de recursos e dependências

Um serviço comum deve fornecer caminho nativo, identidade, revisão/hash, dependências, validação, cópia portátil, importação e publicação. Validadores de PNG/GLB/WAV continuam específicos. Os problemas R01/R02/R04/R05 mostram por que essa integração tem retorno imediato. Acrescentar metadados de origem e licença por recurso e diagnóstico que leve até a referência no inspetor.

### 2. Ciclo de vida de execução e comandos do editor

Definir caminhos explícitos para iniciar, pausar, retomar, parar, reiniciar, viajar e carregar. R03 e R10 são sinais de regras hoje espalhadas entre editor, sessão e menu. A mesma política de entrada e cursor deve ser adaptada aos dois hosts.

Extrair gradualmente operações de edição para comandos/transações com validação, histórico e diagnóstico. [EditorApp](../src/editor/EditorApp.cpp) reúne muitos papéis; a extração deve acontecer por fluxo, preservando testes e APIs úteis. Não proponho reescrever toda a engine, adotar ECS ou inserir uma linguagem de scripts como pré-requisito para a primeira versão.

### 3. Desempenho com orçamento e medição

A cópia isolada de um documento de cerca de 2.000 objetos teve mediana de aproximadamente **0,78 ms por cópia** nas três rodadas de referência, com variação entre execuções. O [inspetor](../src/editor/EditorApp.cpp) faz uma cópia integral antes de verificar se houve edição; o [histórico](../src/editor/EditorApp.cpp) guarda até 64 documentos, sem limite por bytes. Isso é um custo medido do componente, não uma medição completa de FPS ou memória do editor.

[SceneRenderer::load](../src/engine/SceneRenderer.cpp) recarrega modelos na operação; desfazer também passa por esse caminho. [drawGeometry](../src/engine/SceneRenderer.cpp) desenha malhas por objeto e passe. O [terreno](../src/engine/EditableTerrainMesh.cpp) recria a malha quando sua assinatura muda, e o [raycast do terreno](../src/engine/SceneTerrain.cpp) percorre os triângulos após o teste de limites. São candidatos a cache, buffers por região, descarte por câmera e instancing; os gargalos de cada cena precisam ser medidos antes da escolha.

A T25 deve mostrar tempo de quadro e distribuição de picos, CPU por sistema, contagens de desenho, física, carregamento e memória. Tempo de submissão da sombra na CPU deve ser apresentado como CPU; medição de GPU exige instrumentação própria. Definir cenas de referência pequenas/médias e orçamentos por bytes para histórico/recursos. A resposta do menu em R08 já é um alvo concreto.

### 4. Um fluxo de produto reconhecível

Hoje a ilha procedural e as cenas editáveis coexistem. A ilha tem valor como laboratório/regressão, enquanto as funcionalidades novas precisam ser experimentadas no projeto e no runtime exportado. Recomendo um projeto integrado de referência e entradas claras para **Editar projeto**, **Testar projeto** e **Executar distribuição**, identificando o que está sendo executado.

No editor: busca de propriedades, indicação de recurso compartilhado/ajuste local, diagnóstico clicável, estados de ocupado/progresso/cancelamento e preservação do foco/seleção ao voltar de diálogos. No jogo: pausa consistente, escala/contraste e mensagens legíveis nas resoluções suportadas. A aparência profissional também depende de escala, materiais e iluminação coerentes no projeto de referência; a casca da interface sozinha não demonstra isso.

### 5. Compatibilidade e engenharia de entrega

Projetos novos já têm identidade explícita e a exportação conserva nomes lógicos. Projetos legados e cenas ainda dependem de caminhos em pontos importantes. Planejar migrações explícitas e IDs estáveis de cena para renomear/relocalizar sem romper referências ou separar bibliotecas antigas de saves. Manter a política conservadora atual até existir uma migração validada; não enfraquecer assinaturas silenciosamente.

Adicionar um manifesto de build com versão da engine, formatos suportados, configuração e hashes. Conferir o runtime usado na exportação e os arquivos de licença exigidos pelo pacote; hoje a cópia de licenças é condicionada à existência da pasta em [exportProject](../src/engine/ProjectDocument.cpp). Erros de inicialização devem ter apresentação visível e log num local gravável do perfil, inclusive quando o pacote está em pasta protegida. São requisitos de entrega para T24/T26/T27, não falhas reproduzidas aqui em uma instalação limpa.

Não foi encontrada uma pasta Git neste checkout. Recomendo controle de versão e validação automatizada em ambiente reproduzível, com logs/artefatos e fixtures pequenos. Isso deve preservar a suíte local existente e acrescentar os cenários adversariais como regressões oficiais ao corrigir cada problema.

## Ordem recomendada antes da T24

As etapas abaixo são uma proposta de consolidação; não criam novas tarefas TXX nem iniciam implementação.

| Ordem | Trabalho | Critério de saída |
|---|---|---|
| 1 | Recursos: R01, R02 e R04, com coletor comum de dependências R05. | Projeto em caminho Unicode; cópia portátil completa; importação sem escrita redirecionada; todos os ausentes diagnosticados. |
| 2 | Sessão nova/restaurada: R03; política de foco R10. | Novo jogo e carregar têm eventos corretos; alternar aplicações pausa e preserva o teste. |
| 3 | Partidas: R08 e R09; tipos/versões R07. | Pausa responsiva, listagem/exclusão acessível e formatos inválidos recusados sem alterar dados. |
| 4 | Áudio: R06. | Fontes próximas e ações continuam audíveis sob pressão de vozes. |
| 5 | Publicação: R11 e contrato de runtime. | Uma falha preserva o conjunto anterior; exportação identifica a versão e o formato do runtime. |
| 6 | Regressões e demonstração integrada. | Transformar as reproduções em testes permanentes; validar importação → edição → teste → viagens → save/load → pacote. Fazer revisão humana de aparência/controles/áudio. |

R12 foi tratado apenas no registro documental. As pendências de validação humana de T11/T13 e T23 continuam explícitas no plano. Uma revisão não representa aprovação automática dessas entregas.

## Como preparar a Etapa E

| Tarefa | Direção recomendada |
|---|---|
| **T24 — Compilação e distribuição pela interface** | Serviço de build separado da interface, perfis de projeto, execução de processo sem bloquear a janela, progresso/log/cancelamento e exportação transacional. Alteração só de dados usa runtime compatível; alteração C++ aciona compilação. Testar compilador ausente, erro de código, falha de publicação, concorrência e pacote anterior preservado. |
| **T25 — Desempenho e ferramentas de inspeção** | Cenas de referência, métricas verificáveis e correções guiadas pelos custos medidos; começar pelo menu de partidas, histórico/cópias e carregamento/reuso de recursos. Medir CPU e GPU separadamente. |
| **T26 — Compatibilidade, robustez e documentação** | Matriz de formatos/migrações, Unicode, dependências e relocalização, integridade/licenças por recurso, guia atual e fluxo de erro/recuperação. Parte desses cuidados deve entrar na consolidação, antes desta tarefa formal. |
| **T27 — Validação integrada da engine 1.0** | Projeto integrado criado pelo editor, fluxo real Blender, Windows compatível sem ferramentas de desenvolvimento, caminhos Unicode, configuração/permissões/resoluções variadas, animação/áudio avaliados por pessoa e validação do usuário. |

**Resultado desta revisão:** relatório e planejamento concluídos; versão de produto permanece **0.45.0**. Os defeitos reproduzidos estão registrados para correção. A **Etapa E não foi iniciada**. Próximas três tarefas numeradas preservadas: **T24, T25 e T26**.
