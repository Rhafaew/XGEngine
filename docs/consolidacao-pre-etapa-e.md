# Consolidação pré-E — 0.46.0

**Escopo:** correções e melhorias da [revisão geral](revisao-geral-pre-etapa-e.md), autorizadas em 19/11/2026. A execução permanece registrada na T23 com escopo transversal; nenhuma tarefa foi renumerada e a T24 não foi iniciada.

**Estado da entrega:** **T23 — Aguardando validação**, consolidação transversal concluída. **Verificação:** **945 verificações em 39 grupos aprovadas**, incluindo 178 fluxos gráficos; executáveis publicados e conferidos por hash.

## Correções entregues

| Achado | Resultado | Evidência permanente |
|---|---|---|
| R01 — Unicode | Leitura PNG/GLB/clips por callbacks com caminhos nativos. Executável e argumentos do Windows também usam Unicode. | PNG, modelo estático com textura e personagem em caminhos com acento/espaços/caracteres asiáticos; pacote externo Unicode. |
| R02 — Salvar como | Coletor/copiador compartilhado inclui GLBs, texturas, personagem e todos os WAVs, inclusive ajustes/base de prefab. Cópias validadas antes da cena ser publicada. | Reabrir/testar cópia após retirar seus recursos de origem; falha de recurso preserva cena anterior. |
| R03 — Novo jogo | Caminho explícito de reinicialização separado da restauração de saves. Eventos iniciais e pedidos de viagem permanecem ativos. | Portal inicial `once` funciona em Novo jogo; restauração não repete evento. |
| R04 — Importação WAV | Conferência de destino resolvido antes de criar/copiar/publicar, trava exclusiva e verificação do conteúdo. | Junção externa recusada sem gravar; reutilização por conteúdo e importação bloqueada por outra trava. |
| R05 — Dependências | Biblioteca consulta o mesmo coletor e identifica PNG, personagem, áudio e modelos ausentes. Mostra origem/caminho/tipo; seleção de referências locais da cena aberta. | Cena com três dependências ausentes informa três problemas; referências repetidas mantêm suas origens. |
| R06 — Vozes | Até 128 vozes lógicas, até 32 mixadas com prioridade por audibilidade/ação. Fontes virtuais conservam ID/cursor; ação em excesso não elimina loops persistentes. | Fonte próxima sob pressão de 64 distantes; fonte virtual volta ao se aproximar; fim de one-shot e mais de 128 pedidos de ação. |
| R07 — Formatos | Conversão inteira comum confere tipo/intervalo antes de reduzir valores. Aplicada a versões, canais de cor, enums, camadas/máscaras, grade, partes de material, janela/layout e bytes de recurso. | Versões fracionárias/inteiros excessivos recusados sem regravar; cores/camadas sem wrap; suíte de formatos antigos preservada. |
| R08 — Menu de partidas | Pausa principal não consulta a biblioteca. Metadados têm cache por tamanho/data/contexto; bibliotecas acima de 16 arquivos são listadas em segundo plano. | Biblioteca de 128 saves/área com 2.004 objetos; pausa sem leitura e consulta assíncrona. Carregar mantém validação completa. |
| R09 — Excedentes | Teto de criação continua 128, mas listar/excluir funciona acima disso; até 20 mil entradas consultáveis. | 129 arquivos restaurados externamente continuam visíveis e podem ser removidos individualmente. |
| R10 — Foco | Perder foco pausa e libera o cursor, conservando sessão. Retomada explícita; Parar continua restaurando a autoria. Runtime também ignora entrada enquanto está sem foco. | Fluxo do editor preserva inventário/posição/tempo e autoria; retomada e Parar verificados. |
| R11 — Publicação | Estágio, exclusividade, pré-verificação de todos os destinos, cópias anteriores e rollback do conjunto. Contrato do runtime com versão/formatos/configuração/hashes/licenças. | Sete ensaios de publicação, incluindo arquivo bloqueado, falha após substituição, concorrência e falha do próprio rollback com mapa/cópias preservados. |
| R12 — Registro | T22 alinhada como Concluída; histórico preservado. Guia atual e matriz separados das descrições históricas. | [Plano](tarefas.md), [início rápido](inicio-rapido.md) e [compatibilidade](compatibilidade.md). |

O coletor está em [SceneResources](../src/engine/SceneResources.hpp); a camada nativa em [NativeFiles](../src/engine/NativeFiles.hpp); o contrato em [RuntimeContract](../src/engine/RuntimeContract.hpp). [ProjectDocument](../src/engine/ProjectDocument.cpp), o salvamento do editor e a pré-validação de exportação usam o mesmo limite entre autoria e recursos de execução. Não houve reescrita da engine ou adoção de ECS como pré-requisito.

## Melhorias de uso e distribuição

- **Demonstração integrada** na tela inicial, com [duas áreas](../assets/engine-demo/Projeto.engine.json), manequim, terreno/água, materiais, luz, física, mecanismos, áudio, itens opcionais, bolsa, HUD e saves. Roteiro e origem de recursos no [README da demonstração](../assets/engine-demo/README.md); geração reproduzível por script.
- Identificação da versão do editor na tela inicial e distinção documentada entre editar/testar um projeto, jogar o pacote e abrir a ilha experimental.
- Licenças obrigatórias conferidas por hash; alteração de licença ou gerador do manifesto passa a depender da publicação do runtime. Pacote é verificado antes de concluir a exportação.
- Erro de inicialização do runtime com mensagem do Windows e log gravável no perfil, sem depender da pasta do executável. Testes de smoke não abrem mensagem modal.
- Compilações da mesma configuração e publicações simultâneas usam travas separadas. Não há encerramento de processos do usuário nem criação de um segundo executável público.

O rollback cobre falhas detectadas pela operação. Se o próprio rollback for bloqueado, as cópias e um mapa JSON dos destinos são preservados e o erro exige verificação, sem alegar restauração bem-sucedida. Interrupção de energia/processo não oferece atomicidade conjunta de múltiplos arquivos: cada substituição é atômica e o mapa/cópias apoiam a recuperação. A T24 poderá evoluir para versões internas com apontador ativo.

## Validação

**945 verificações em 39 grupos aprovadas**, incluindo 178 fluxos gráficos; executáveis publicados e conferidos por hash.

[ConsolidationTests](../tests/ConsolidationTests.cpp) transforma os ensaios da revisão em regressões. [ConsolidationWorkflows](../tests/ConsolidationWorkflows.inl) verifica o host/editor real, cópia portátil, demonstração integrada e sua entrada inicial. [PublicationTests](../tests/PublicationTests.ps1) injeta falhas apenas em arquivos próprios do ensaio. Fixtures de exportação de dados têm contratos/licenças explicitamente simulados; os fluxos gráficos e o smoke externo usam o runtime realmente compilado.

Medição local, com 128 saves e área de 2.004 objetos: abrir a pausa sem consultar arquivos levou aproximadamente **0–0,0002 ms** no ensaio (abaixo de uma medição útil de quadro). Três consultas com cache mediram **115,803 / 105,146 / 107,735 ms**, mediana **107,735 ms**, contra mediana de **519,389 ms** da revisão anterior. A consulta continua sujeita ao custo do sistema de arquivos; ocorre em segundo plano na interface. São observações desta máquina, não garantia de latência ou medição de FPS. A T25 deve definir orçamentos e instrumentação completos.

A preparação do primeiro novo teste gráfico de Salvar como usou a fila errada do seletor simulado. Foi corrigida; depois, o caso foi fortalecido com personagem/PNG/WAV e remoção das origens. Não foi tratado como falha de produto ou resultado aprovado antes da correção.

## Limites e próximos trabalhos

Os achados R01–R11 estão implementados; R12 foi alinhado no registro. As direções de médio prazo da revisão continuam nas tarefas planejadas: build pela interface (T24), perfil CPU/GPU/cache/histórico e otimizações medidas (T25), migrações/relocalização/documentação ampliada (T26) e validação integrada externa (T27). Isso inclui evolução de direção de arte, materiais mais completos, identidade estável de cenas e extração gradual de comandos, conforme critérios e medições.

Não foram executados Blender real, instalação limpa de Windows, outra GPU nem avaliação humana de naturalidade das animações/áudio. A inspeção visual de capturas não substitui esses testes. Pendências de validação humana de T11/T13 e aprovação do usuário da T23 permanecem explícitas.

**Próximas três tarefas numeradas:** T24 — Compilação e distribuição pela interface; T25 — Desempenho e ferramentas de inspeção; T26 — Compatibilidade, robustez e documentação. Aguardar a validação desta consolidação e orientação do usuário antes de avançar.

## Ajuste posterior — áudio 0.46.1

O feedback de áudio da demonstração originou o [refinamento registrado separadamente](refinamento-audio-integrado.md), ainda na T23. Os resultados 0.46.0 acima permanecem como referência histórica.
