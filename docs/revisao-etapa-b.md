# Revisão da Etapa B — Construção e organização de cenas

**Data:** 17/11/2026. **Base analisada:** versão 0.30.0, T07 a T10, com as integrações de persistência, recuperação, reimportação, teste e exportação.

**Resultado da revisão original (0.30.0):** a etapa oferece a base prevista para construir cenas com vários objetos, hierarquia, componentes e recursos reutilizáveis. Foram confirmados dois defeitos, um na renomeação de cenas grandes e outro na preservação de pequenas rotações locais de prefabs, com recomendação de consolidar antes da T11. As correções e melhorias viáveis foram implementadas posteriormente, após autorização, na [consolidação 0.31.0](#consolidação-executada--versão-0310).

A revisão original foi uma entrega de análise, sem alterações no programa. O diagnóstico abaixo preserva o estado da 0.30.0; a resolução está registrada ao final. A consolidação T06/T10 foi aprovada em 18/11/2026 pelo pedido de iniciar a Etapa C/T11. O estado atual, incluindo a entrega T11 na versão 0.32.0, permanece no [plano principal](tarefas.md).

## Verificação realizada e seus limites

- Leitura das implementações de seleção, manipuladores, organização da árvore, transformações locais/mundiais, componentes, vínculos/publicação de prefabs e seus consumidores no editor/runtime.
- Conferência das rotas de salvar, renomear, recuperar, desfazer/refazer, reimportar e exportar, além dos guias e testes existentes.
- Reexecução de **17 grupos: 433 verificações passaram**, sendo 335 sem GPU e 98 fluxos gráficos do editor. Os fluxos usam interface/backend reais e substituem o seletor nativo por respostas de teste. A execução levou aproximadamente 15 segundos nesta máquina.
- Três cenários adicionais, executados diretamente nas funções de produção com as bibliotecas Release atuais, reproduziram os dois defeitos descritos abaixo. Um deles também confirmou que o salvamento comum protege o original na mesma condição em que a renomeação falha.
- Todos os ensaios adicionais usaram arquivos criados exclusivamente para a revisão. Não foram incorporados à suíte oficial e **não representam correções aprovadas**.

Os testes existentes passaram, mas não cobrem essas condições. Não houve nova operação manual do Blender, dos seletores nativos ou da animação/física da ilha original. Os testes gráficos existentes foram reexecutados; os ensaios adicionais não clicaram nos botões da interface, e a ligação com os comandos foi conferida no código. Não foi realizado um novo ensaio independente do executável exportado nesta revisão; as verificações dessa publicação continuam registradas na entrega T10. Não foram medidos FPS, memória ou tempos de interação em cenas grandes; as recomendações de desempenho abaixo decorrem do código, sem atribuir números não medidos.

## Avaliação das tarefas

| Tarefa | Recursos e ferramentas conferidos | Avaliação e melhorias |
|---|---|---|
| **T07 — Seleção múltipla e controle dos objetos** | Ctrl/Shift na lista/visão, objeto ativo, seleção total, manipuladores e campos coletivos, duplicar/excluir subárvores, ocultar/bloquear e histórico por gesto. | Boa base de edição: selecionar pai e filho evita aplicar a transformação duas vezes; operações protegem descendentes ocultos/bloqueados. Ocultação continua sendo de autoria, enquanto Modelo ativo afeta o jogo. Melhorar a indicação do objeto ativo/pivô e o motivo de comandos indisponíveis; depois, seleção por retângulo e edição de propriedades comuns com indicação de valores diferentes. Escala coletiva uniforme é uma limitação explícita, não um defeito encontrado. |
| **T08 — Hierarquia e parentesco** | Árvore expansível, grupos vazios, agrupar/desagrupar, escolha de pai, manter transformação mundial, coordenadas locais/mundiais, ciclos e herança de flags. | Matrizes mundiais compartilhadas dão coerência ao desenho, seleção, apoio e volumes de colisão. A recusa de operações que exigiriam armazenar cisalhamento evita deformações silenciosas. Explicar esse caso com orientação sobre escala uniforme no pai. Melhorar busca na árvore, revelar/enquadrar o selecionado e arrastar objetos entre pais com prévia do destino; preservar expansão por cena é uma conveniência posterior. |
| **T09 — Componentes configuráveis** | Transformação obrigatória, Modelo e Colisão por caixa opcionais, ativação independente, dependências, caixas manuais, visualização e formatos anteriores. | Dados de autoria permanecem separados da simulação; remover um componente preserva identidade, transformação e filhos. O catálogo inicial é suficiente para a etapa. Priorizar seções recolhíveis e regras de disponibilidade coerentes: a raiz vinculada de prefab, por exemplo, não aceita Modelo/Colisão, mas o inspetor ainda permite tentar a ação e só então informa o erro. Preparar uma forma comum de descrever/validar propriedades antes de acrescentar materiais, luzes e áudio, sem impor um ECS completo. |
| **T10 — Prefabs** | Criar recurso portátil, instanciar, IDs próprios, vínculos persistidos, ajustes locais, atualizar/restaurar, publicar/desvincular, duplicação, exclusões/adições e origem ausente. | Reutilização e atualização explícita são uma boa escolha. Foi reproduzida perda de pequenas rotações locais. Depois da correção, mostrar quais propriedades diferem da origem, estado da origem e prévia das alterações antes de restaurar/publicar; oferecer restauração por propriedade/componente. Arraste para a visão e atualização de várias instâncias podem vir depois. Variantes e aninhamento continuam fora da primeira entrega. |

### Integrações que sustentam a etapa

| Fluxo | Resultado observado e atenção necessária |
|---|---|
| **Salvar, reabrir e formatos** | Leitura v1–v4, escrita v3 sem vínculos/v4 com vínculos e validação de componentes desconhecidos preservam a evolução. Salvar/Salvar como prepara cena/projeto antes de publicar e detecta revisão externa. A renomeação usa outra rota e não mantém a mesma garantia para tamanho do documento: defeito 1. |
| **Recuperação e histórico** | Recuperação inclui componentes, hierarquia e bases dos prefabs; não substitui silenciosamente o original. Há limite de tamanho também na cópia. O histórico guarda até 64 documentos completos; o custo cresce com objetos e bases de comparação. Medir antes de substituir snapshots por comandos/deltas ou definir orçamento de memória. |
| **Reimportação Blender** | Ajustes locais, componentes, parentesco e instâncias locais são preservados pelo documento. O complemento ainda fornece uma cena estática plana; não transforma automaticamente coleções em prefabs nem importa animações pelo editor. A evolução do complemento deve respeitar IDs e versões, sem substituir o trabalho de T13. |
| **Teste e exportação** | A sessão de teste mantém estado temporário separado; alterações de autoria ficam bloqueadas durante a simulação. O runtime recebe objetos expandidos e recursos necessários, sem depender dos arquivos de prefab. Exporta a cena inicial usando runtime pré-compilado; transições e compilação empacotada continuam nas tarefas próprias. |
| **Recursos e arquivos de prefabs** | Publicação confere revisão e usa trava própria, prepara/verifica recursos e publica o JSON. Origem ausente não impede usar os objetos já presentes. Desfazer a cena não desfaz uma publicação externa, como já explica a interface. Revisões antigas de GLBs são mantidas; limpeza futura exige análise de referências em todas as cenas e cópias, com prévia e confirmação explícita. |

As colisões continuam sendo **caixas alinhadas ao mundo (AABB)**. Uma malha rotacionada/curva pode ter um volume físico maior que sua superfície; a hierarquia não converte isso em colisão precisa. Essa evolução pertence à T14. Inventário, coleta, água e saves de progresso da ilha não passam automaticamente a fazer parte de cenas editáveis; suas integrações continuam no plano. Não há motivo para introduzir objetivos ou contadores de coleta.

## Defeitos confirmados

### 1. Alta, em cenas grandes — Renomear pode substituir uma cena legível por uma que o editor recusa abrir

**Reprodução:** carregar um prefab válido com 8.500 nós (raiz e 8.499 caixas de colisão manuais), instanciá-lo em uma cena e renomear uma cena já salva usando essa edição em memória. O recurso de origem tem **8.286.482 bytes**, abre normalmente e respeita os limites de quantidade/estrutura. Com os objetos instanciados e suas bases de comparação, a cena renomeada tem **20.167.121 bytes**, acima dos **16.777.216 bytes (16 MiB)** aceitos pelo leitor.

**Resultado:** a função de renomeação retorna sucesso, remove o arquivo anterior e atualiza o manifesto para o novo arquivo; reabrir esse arquivo falha com “Arquivo de cena muito grande.”. Trata-se de um ensaio sintético de limite, não de uma constatação de falha em pequenas cenas comuns. Os dados continuam no JSON grande, mas ficam inacessíveis pelo fluxo normal de abertura.

**Controle no mesmo ensaio:** Salvar comum recusa essa edição e preserva a revisão anterior do arquivo. Portanto, não é correto dizer que todo salvamento tem a falha.

**Causa:** [SceneDocument::save](../src/engine/SceneDocument.cpp) valida os dados mas não limita o texto serializado, enquanto a leitura limita o tamanho. [saveDocuments](../src/editor/EditorPersistence.cpp) relê/verifica o arquivo preparado antes de publicar. Já [renameSceneFile](../src/editor/SceneFiles.cpp) publica o temporário e remove o original sem essa verificação. O [comando de renomear](../src/editor/EditorApp.cpp) chama essa rota; a consulta de revisão posterior ocorre depois da modificação dos arquivos.

**Correção recomendada:** compartilhar a preparação/validação da gravação entre salvar e renomear; verificar o resultado serializado antes de substituir qualquer original ou atualizar o manifesto. Aplicar uma política coerente de limite na escrita/leitura/recuperação, com mensagem clara. Evitar permitir a construção de uma edição que não poderá ser salva sem pelo menos avisar e oferecer uma saída. Não basta retirar o limite de leitura sem avaliar memória, recuperação e tamanho das bases de prefabs.

**Critérios de correção:** acima do limite, arquivo anterior e manifesto permanecem byte a byte intactos; edição em memória e recuperação permanecem disponíveis. Cobrir renomeação para outro nome e para o mesmo caminho, com/sem projeto; uma cena próxima do limite deve salvar, reabrir e recuperar. Acrescentar regressões às verificações de arquivos/persistência e um fluxo gráfico do comando real.

**Tarefas de origem:** persistência de T06 e integração com o crescimento de dados de T10. Corrigir esse ponto primeiro na consolidação, sem iniciar T11.

### 2. Média — Atualizar prefab descarta uma pequena rotação local mesmo preservando ajustes

**Reprodução A:** instanciar um prefab simples, girar um filho **0,1°** no eixo Y e atualizar a instância com preservação de ajustes locais, usando a mesma origem. A rotação passa de **0,1° para 0°**.

**Reprodução B:** partir da mesma rotação local, remover esse filho na origem e atualizar preservando ajustes. O filho é removido da instância, embora a regra documentada determine conservar nós editados como objetos locais. As duas reproduções têm a mesma causa.

**Causa:** [rotationEqual](../src/engine/Prefab.cpp) trata essa diferença de quaternion como igualdade. Essa comparação decide tanto a preservação da propriedade quanto se um nó removido na origem foi editado localmente. O [critério das ferramentas de transformação](../src/editor/TransformTools.cpp) tem precisão diferente: o editor aceita um ajuste que o sistema de prefab depois considera inexistente.

**Correção recomendada:** compartilhar um critério de equivalência de rotações com precisão adequada à edição; manter equivalência entre `q` e `-q` e tolerância ao ruído numérico. Aplicá-lo à atualização e à classificação de nós removidos. A correção deve preservar o ajuste real sem marcar todos os objetos como diferentes por pequenas diferenças de cálculo.

**Critérios de correção:** ajustes de 0,1° e outros pequenos valores suportados permanecem ao atualizar, inclusive depois de salvar/reabrir; um filho assim editado sobrevive à remoção na origem. Rotações matematicamente iguais com quaternion de sinal invertido não geram ajustes falsos; Restaurar origem continua removendo os ajustes explicitamente. Acrescentar regressões em [PrefabTests](../tests/PrefabTests.cpp) e no fluxo do inspetor.

**Tarefa de origem:** T10; correção ainda não iniciada.

## Melhorias recomendadas depois das correções

Estas são propostas de evolução, não outros defeitos reproduzidos.

1. **Tornar o inspetor mais claro.** Seções recolhíveis para Transformação, Hierarquia, Componentes e Prefab; indicação persistente de Local/Mundial, objeto ativo e estados herdados. Desabilitar operações incompatíveis com uma explicação visível. Mostrar valores diferentes ao editar uma seleção e manter um comando = uma ação de desfazer. Evitar histórico/estado pendente quando a operação não muda dados.
2. **Dar visibilidade aos ajustes de prefabs.** Mostrar origem disponível/ausente, revisão diferente e alterações locais; oferecer comparação e restauração seletiva. Antes de publicação/restauração, apresentar o alcance da ação. Manter atualização explícita, sem surpreender o usuário com alterações automáticas em outras instâncias.
3. **Melhorar o trabalho com a árvore e recursos.** Busca de objetos, revelar selecionado, indicação de destino ao mudar pai e arraste de prefab com a mesma prévia/cancelamento dos GLBs. Não acrescentar atalhos conflitantes sem combinar com o usuário.
4. **Consolidar operações e validações.** Reutilizar preparação de gravação, comparação de transformações e regras de disponibilidade dos comandos. Separar progressivamente a sessão/documento da interface, evitando repetir regras em botão, atalho, recuperação e biblioteca. Manter mudanças pequenas e verificadas; não é necessário trocar o renderizador nem reescrever tudo em ECS.
5. **Medir o custo da edição.** O [grafo de cena](../src/engine/SceneGraph.cpp) é reconstruído em vários consumidores, [prefabFor](../src/engine/Prefab.cpp) também reconstrói a hierarquia e o [carregador de modelos](../src/engine/SceneRenderer.cpp) recria recursos ao carregar documentos. Medir cenas com hierarquia e múltiplas instâncias: latência de seleção/manipulação/undo, abertura/atualização, memória do histórico e tamanho do JSON. Se justificado, reutilizar grafo por revisão e modelos por conteúdo/revisão, invalidando corretamente ao editar/reimportar.
6. **Diagnosticar dependências sem apagar dados.** Oferecer identificação/relocalização de arquivos ausentes e relatório de recursos usados/não usados. Hoje o carregador percorre todos os recursos registrados na cena, inclusive os sem objeto atual; referências antigas podem continuar relevantes às bases de prefabs e ao histórico. Qualquer limpeza precisa conhecer essas dependências e não deve remover arquivos automaticamente.

## Preparação da T11 e ordem sugerida

| Ordem | Trabalho proposto | Resultado verificável |
|---|---|---|
| **1** | Corrigir a gravação/renomeação acima do limite. | Nenhuma operação publicada pelo editor produz uma cena que o próprio leitor rejeita; originais e manifesto preservados em falha. |
| **2** | Corrigir a precisão dos ajustes de rotação de prefabs. | Atualizar preserva a edição aceita pelo inspetor e mantém nós editados quando removidos da origem. |
| **3** | Consolidar o uso do inspetor e explicações de proteção/origem. | Funções existentes ficam mais fáceis de descobrir e comandos indisponíveis explicam o motivo. Melhorias maiores de árvore/arraste podem esperar. |
| **4** | Definir o contrato mínimo de materiais da T11 e então implementá-la após orientação do usuário. | Recurso de material com identidade própria, atribuição por objeto/parte da malha, referências portáteis a texturas e regra explícita para recurso compartilhado versus ajuste da instância. |

Na T11, começar por cor e textura-base com o mesmo resultado em edição, teste e exportação. Definir persistência, migração, histórico, recuperação e mesclagem em prefabs desde o início; modificar uma instância não deve alterar acidentalmente todas que usam o mesmo modelo/material. Rugosidade, metalicidade e normal devem acompanhar a capacidade efetiva do shader, com parâmetros que realmente funcionem. Iluminação/sombras continuam na T12 e personagens/animações na T13.

**Estado ao encerrar a revisão original:** análise concluída; dois defeitos confirmados e propostas priorizadas; nenhuma correção implementada naquele momento. **Próximas três tarefas do plano, após a consolidação e autorização de avanço:** T11 — Materiais e texturas editáveis; T12 — Iluminação e sombras no editor e no jogo; T13 — Personagens e animações como recursos.

## Consolidação executada — versão 0.31.0

**Estado:** Concluída — aprovada em 18/11/2026 pelo pedido de iniciar a Etapa C/T11. Autorização original: executar as correções recomendadas e outras melhorias viáveis antes da Etapa C. T06 foi tratada e verificada primeiro, seguida de T10; histórico e numeração preservados. T11 não foi iniciada durante esta consolidação; sua entrega posterior está no [plano principal](tarefas.md).

### Resolução dos defeitos

1. **Gravação e renomeação:** [SceneDocument](../src/engine/SceneDocument.cpp) compartilha um limite de 16 MiB para leitura/escrita e oferece serialização com validação de tamanho antes de criar/substituir arquivos. [prepareSceneFile](../src/editor/EditorPersistence.cpp) prepara, reabre e confere a revisão da cena tanto para Salvar quanto para renomear. A renomeação no mesmo caminho usa a transação de Salvar; a mudança de caminho só publica uma cena validada antes de retirar o original. [Recuperação](../src/editor/RecoveryStore.cpp) segue o limite por arquivo e preserva a cópia anterior em falha. [Operações de prefab](../src/editor/PrefabPanel.cpp) conferem o tamanho antes de inserir/atualizar e antes de publicar novos vínculos. O documento de origem válido não é suficiente para garantir que uma instância, com suas bases adicionais, caiba no limite; essa verificação passou a ser explícita.
2. **Pequenas rotações:** [sameRotation](../src/engine/TransformComparison.hpp) é usada pelas ferramentas de transformação e pela mesclagem de prefabs. Preserva ajustes de 0,01° a 0,1°, trata `q`/`-q` como equivalentes e tolera ruído numérico. Tanto a atualização da propriedade quanto a decisão de conservar um nó editado removido na origem seguem o mesmo critério.

### Melhorias incluídas

- Seções Hierarquia, Prefab e Componentes recolhíveis, sem alterar o documento/histórico.
- [Resumo de ajustes](../src/engine/Prefab.cpp) com quantidades de objetos modificados, adicionados e excluídos e propriedades locais do objeto selecionado. Posicionamento/pai da raiz ficam fora da contagem.
- Conferência inicial/manual da origem, distinguindo mesma revisão, revisão diferente, arquivo ausente e falha de leitura. Não há atualização ou gravação automática.
- Operações incompatíveis indisponíveis com orientação: componentes na raiz vinculada e desagrupar objetos de uma instância. Os demais comandos continuam protegidos pelas validações do documento.
- Atualizar/restaurar sem alterações não cria histórico/estado pendente. Os recursos continuam sendo validados/carregados antes de considerar o comando sem mudanças.

### Verificação da consolidação

- **444 verificações passaram em 17 grupos:** 341 sem GPU e 103 fluxos gráficos; onze cenários novos incorporados à suíte oficial. Testes anteriores de migração, proteção, componentes, reimportação, histórico e exportação continuam passando.
- As regressões de tamanho cobrem Salvar direto/coordenado e Renomear com/sem projeto e mesmo/outro caminho; conferem originais/manifesto byte a byte, memória e temporários. Cena próxima do limite salva/reabre/recupera; excesso preserva a recuperação anterior. O fluxo gráfico aciona o botão real de renomear e verifica a proteção da cópia anterior; outro fluxo recusa a inserção que tornaria a cena impossível de salvar.
- As regressões de prefabs cobrem rotações persistidas, restauração explícita, filho editado removido na origem, sinal do quaternion/ruído, contagem de ajustes e atualização pelo inspetor com histórico. Outros fluxos conferem origem alterada/ausente, seções recolhíveis e operações inativas.
- Uma execução intermediária falhou no teste antigo de recentes após redimensionar. Foi reforçado o isolamento da rolagem da janela pai entre testes que compartilham o contexto ImGui, mantendo as verificações de filtro/limites e acrescentando a exigência de lista visível. A execução direcionada e a suíte completa final passaram. Não foi atribuída essa falha às funcionalidades novas.
- Compilação Release sem novos avisos. Capturas em 1440×900/1100×700 inspecionadas; editor publicado abriu início, demonstração, edição/teste do projeto v4, e nova exportação executou o runtime real por 12 quadros a partir de outra pasta. Captura do runtime inspecionada. Ilha original abriu, mantendo os dois avisos de glifos já existentes. Hashes dos três executáveis publicados e do runtime exportado conferidos; preferências/recuperações pessoais preservadas.

### Limites e propostas que continuam no plano

O limite de 16 MiB permanece; a recuperação inclui seus metadados nesse orçamento, portanto precisa de margem. Outras operações de edição ainda podem fazer a cena crescer: Salvar/Recuperar recusam o excesso preservando o arquivo anterior, e o usuário pode desfazer/reduzir/distribuir conteúdo. A exportação continua restrita à cena inicial; dividir conteúdo não cria transições automaticamente.

O resumo de ajustes não inclui restauração por propriedade nem prévia de publicação. Estado recolhido das seções vale para a sessão; origem é conferida inicialmente e pelo botão, sem monitoramento automático. Busca/revelação na hierarquia, arraste de prefabs, variantes/aninhamento, atualização coletiva, limpeza de dependências e otimizações maiores continuam propostas futuras. Não foram alterados atalhos, física, renderizador ou componentes de materiais. Não houve novo teste manual do Blender/seletor nativo.

**Como experimentar:** consultar o [guia da 0.31.0](editor.md#consolidação-da-etapa-b--versão-0310). **Próximas tarefas principais após validação:** T11 — Materiais e texturas editáveis; T12 — Iluminação e sombras no editor e no jogo; T13 — Personagens e animações como recursos.
