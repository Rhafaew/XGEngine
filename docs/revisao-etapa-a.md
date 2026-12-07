# Revisão da Etapa A — Editor e engine

**Data:** 17/11/2026. **Base analisada:** versão 0.25.0, T01 a T06 e seus fluxos compartilhados de cenas, transformações, histórico, Blender, teste e exportação.

**Resultado da revisão original (0.25.0):** a Etapa A oferece o ciclo básico de trabalho previsto. Recomendo consolidar a segurança do salvamento e das trocas de projeto antes da T07. A revisão encontrou cinco problemas reproduzíveis que a suíte atual ainda não cobre. Recursos adicionais de conveniência podem entrar gradualmente depois dessa correção.

A revisão original foi uma entrega de análise, sem mudanças de produção. Após autorização do usuário, as correções foram implementadas na consolidação 0.26.0, registrada ao final. Os achados abaixo preservam o diagnóstico da base 0.25.0. O estado atual permanece no [plano principal](tarefas.md); T06 aguarda validação e T07 não foi iniciada.

## Verificação realizada

- Leitura das implementações de biblioteca, importação/identificação, arraste/apoio, interface/diagnóstico, projetos recentes e recuperação; inspeção das rotas compartilhadas de abrir, salvar, renomear, desfazer/refazer e exportar.
- Reexecução dos **12 grupos existentes: 280 verificações passaram**, incluindo os 58 fluxos gráficos do editor.
- Cinco verificações adicionais, usando o editor real e projetos temporários, **reproduziram os cinco problemas abaixo**. São reproduções de falhas, não correções nem novos testes aprovados incorporados à suíte oficial. Somente o seletor nativo foi substituído por respostas de teste, como nos testes de integração existentes.
- Os ensaios de falha de gravação e de sobrescrita afetaram exclusivamente arquivos produzidos para a revisão. Nenhum projeto pessoal foi utilizado.

Passar nos testes existentes comprova os cenários cobertos; não elimina as lacunas identificadas pelos ensaios adicionais. Não executei o Blender nem fiz uma nova validação manual dos seletores nativos do Windows nesta revisão. Também não medi desempenho com projetos grandes; as observações de custo abaixo decorrem do código, sem atribuir tempos ou taxas de quadros não medidos.

## Avaliação de cada tarefa

| Tarefa | Recursos e ferramentas conferidos | Avaliação e melhorias |
|---|---|---|
| **T01 — Biblioteca do projeto** | Pastas/subpastas, busca global, filtros, seleção, informações, atualização e abertura de cenas/projetos com proteção de alterações. | Base útil e organizada. A varredura tem limites e avisos, ignora links/pastas internas e a lista usa recorte das linhas visíveis. Melhorar atualização externa, busca consistente com acentos, abrir a localização no Explorador e indicação de recurso ausente. Miniaturas são uma melhoria posterior de navegação. |
| **T02 — Importação e identificação** | GLB estático, validação, cópia para o projeto, SHA-256/IDs persistentes, reutilização por conteúdo, conflitos de nomes e restauração de arquivo ausente. | A identidade por conteúdo e a separação entre importar e instanciar são boas bases. É necessário proteger o catálogo contra destinos indevidos de Salvar como. Depois: importação de vários arquivos com resultado por item, prévia e ferramenta para localizar/repor recursos ausentes. |
| **T03 — Arraste para a cena** | Prévia, triângulos transformados com colisão, plano Y=0, cancelamento, validação de mudança do arquivo, apoio pela base e uma ação de desfazer por inserção. | O fluxo básico está coberto e pode ser mantido. Melhorias: opções explícitas de encaixe durante a inserção e orientação pela superfície, com prévia correspondente. Apoio do centro da base não garante que um objeto largo fique inteiramente apoiado; isso é uma limitação conhecida, não uma regressão encontrada. |
| **T04 — Interface e diagnóstico** | Divisórias, limites de tamanho, layout persistente/restauração, mensagens com contexto, filtros, cópia/limpeza e atalhos por foco. | Boa separação entre edição, recursos e diagnóstico. Melhorar consistência dos termos/acentos, resumos de erro com detalhes técnicos disponíveis, estado visível de gravação/recuperação e tratamento de erro do seletor nativo. Mostrar progresso nas operações demoradas deve acompanhar a evolução do carregamento. |
| **T05 — Abertura e recentes** | Tela inicial, criação, abertura validada, demonstração, retorno à edição, 20 recentes, busca, data e remoção sem apagar projetos. | O fluxo diário está disponível. Faltam proteção de escrita entre janelas, mesclagem dos recentes e consistência ao falhar/cancelar uma troca. A criação seria mais clara com Nome, Pasta e uma prévia do diretório final, evitando usar um seletor de arquivo para representar a criação de uma pasta. |
| **T06 — Cópias e recuperação** | Intervalo de 30 s, bloqueio durante gestos/campos/diálogos/teste, comando manual, cenas novas, configurações pendentes, data, restaurar/ignorar/adiar e trava de cópia ativa. | A recuperação separada dos originais é a escolha correta. A trava protege a cópia, mas não impede outra janela de gravar a cena original. O salvamento explícito após restaurar também usa a rota que pode ficar parcial. Depois de corrigir isso, melhorar última cópia/horário visível, detecção de original modificado e preferências de intervalo/retenção. Modelos continuam sendo referências, conforme documentado. |

### Fluxos anteriores que sustentam a Etapa A

- **Cenas e projetos:** há separação de manifesto, cena inicial, cenas secundárias, recursos e progresso do jogo. Criação, primeiro salvamento, cópia portátil e renomeação já existem. O principal ajuste é dar a abrir/salvar/trocar uma regra consistente de confirmação e falha.
- **Seleção, transformações e navegação:** manipuladores, campos numéricos, grade, apoio, vistas, órbita/pan/zoom e desfazer/refazer dão uma base para a T07. Seleção múltipla e parentesco continuam pertencendo à Etapa B.
- **Blender:** o formato de exportação, referências e regras de preservação de ajustes locais continuam úteis. A integração ainda é de cena/modelo estático; importação geral de FBX e configuração de personagens/animações permanecem na T13.
- **Testar e exportar:** a simulação reaproveita o controlador; exportar usa o runtime compilado e a cena inicial. Essas funcionalidades não equivalem a compilar C++ pela interface nem exportar um mundo com transições. T20 e T24 mantêm esses escopos.
- **Jogo original:** ilha, água, inventário e saves de partidas permanecem separados das cenas editáveis. Esta revisão não reavaliou a física/animação desse jogo nem antecipou sua integração no editor.

## Problemas confirmados na revisão original

### 1. Alta — Salvar como aceita sobrescrever o catálogo interno

**Reprodução:** importar um GLB para um projeto; escolher o JSON do catálogo interno como destino de Salvar como. A operação retorna sucesso, grava uma cena nesse arquivo e a biblioteca deixa de abrir.

**Causa observada:** a validação de destino protege a fonte Blender e o manifesto do projeto, mas não o catálogo e os demais recursos internos. A reprodução forneceu esse destino pelo seletor substituído; não significa que o editor escolha esse caminho automaticamente. O seletor nativo pode pedir confirmação de sobrescrita, mas o editor ainda precisa rejeitar um destino incompatível com uma cena.

**Correção recomendada:** validar o tipo e a função do destino antes de qualquer cópia/gravação; recusar metadados internos, fontes e arquivos de modelos. Usar equivalência de caminhos apropriada ao Windows nas proteções.

**Critério:** tentar salvar sobre catálogo, manifesto, fonte ou modelo gera uma orientação clara; os bytes desses arquivos permanecem intactos. Salvar sobre uma cena compatível continua funcionando.

**Evidência:** [validação e gravação do editor](../src/editor/EditorApp.cpp), [catálogo da biblioteca](../src/engine/AssetLibrary.cpp).

### 2. Alta — Uma falha de salvamento pode deixar cena e projeto em revisões diferentes

**Reprodução:** alterar a cena e o título do projeto; impedir temporariamente a substituição do manifesto; usar Salvar. A operação informa falha, porém a cena já foi alterada no disco e o manifesto permanece anterior.

**Causa observada:** os arquivos individuais usam publicação atômica, mas a cena é publicada antes de gravar o projeto. Atomicidade individual não garante a operação conjunta. A edição continua marcada como pendente, o que preserva a possibilidade de nova tentativa, mas o estado em disco já mudou parcialmente.

**Correção recomendada:** preparar e validar as duas gravações antes da publicação; manter versões anteriores e uma estratégia de restauração se a segunda parte falhar. Se uma restauração também falhar, informar precisamente quais arquivos foram preservados ou alterados. Aproveitar a mesma regra no salvamento de uma edição recuperada.

**Critério:** falhar ao publicar qualquer parte preserva a revisão anterior do conjunto, ou deixa uma recuperação explícita e diagnosticada. A cópia de recuperação não é removida enquanto o salvamento completo não for confirmado.

**Evidência:** [sequência de salvamento](../src/editor/EditorApp.cpp), [gravação de cenas](../src/engine/SceneDocument.cpp), [gravação de projetos](../src/engine/ProjectDocument.cpp). A [renomeação de cenas](../src/editor/SceneFiles.cpp) já possui tratamento de restauração que pode orientar a solução.

### 3. Alta em edição simultânea — Duas janelas podem sobrescrever a mesma cena sem aviso

**Reprodução:** abrir o mesmo projeto em duas instâncias do editor. A primeira salva uma alteração; a segunda, com uma versão antiga em memória, salva outra. A segunda retorna sucesso e substitui a alteração da primeira sem detectar conflito.

**Causa observada:** a exclusividade da T06 é da cópia de recuperação. Não há exclusividade de escrita do projeto nem conferência da revisão do arquivo original antes de salvar.

**Correção recomendada:** inicialmente, permitir um escritor por projeto e oferecer aviso/modo de leitura na segunda janela. Também detectar alterações externas desde a abertura/última gravação; oferecer recarregar ou Salvar como. Isso atende tanto múltiplas janelas quanto mudanças feitas fora do editor.

**Critério:** a segunda janela ou uma alteração externa não pode substituir silenciosamente uma revisão mais recente; o usuário recebe uma decisão clara sem perder sua edição em memória.

**Evidência:** [abertura e salvamento](../src/editor/EditorApp.cpp), [escopo da trava de recuperação](../src/editor/RecoveryStore.cpp).

### 4. Média — Uma troca malsucedida pode deixar a edição em estado misto

**Reprodução:** alterar dados da cena e o título do projeto, tentar abrir um projeto inexistente e escolher Descartar. A abertura falha; a cena anterior e suas alterações continuam, mas o título pendente já foi substituído pelo título salvo.

**Correção recomendada:** validar/preparar o destino antes de efetivar o descarte e a troca. Falhar ou cancelar deve manter um contexto consistente; o descarte deve corresponder à ação efetivamente concluída. Conferir também a criação/abertura por seletor cancelado depois da decisão sobre alterações.

**Critério:** título, versão, cena, histórico, indicador de alterações e cópia de recuperação obedecem à mesma decisão, inclusive quando o próximo arquivo não abre.

**Evidência:** [diálogo de alterações e execução das ações](../src/editor/EditorApp.cpp).

### 5. Média — Os recentes podem perder entradas de outra janela

**Reprodução:** uma janela abre A; outra abre B; a primeira abre C. Como a primeira ainda guarda uma lista antiga em memória, grava C/A e elimina B dos recentes. Os arquivos dos projetos permanecem intactos.

**Correção recomendada:** reler e mesclar a lista no momento da alteração, com serialização da atualização para evitar outra corrida de escrita. Aplicar a deduplicação e o limite após a mesclagem. A remoção deve retirar apenas a referência solicitada.

**Critério:** abrir A/B/C em janelas diferentes preserva os três recentes; remover uma entrada não remove inclusões recentes feitas pela outra janela.

**Evidência:** [atualização dos recentes no editor](../src/editor/StartScreen.cpp), [persistência dos recentes](../src/editor/RecentProjects.cpp).

## Melhorias técnicas e de uso após as correções

Estas são recomendações de evolução, não outros defeitos reproduzidos nem exigências para reescrever a engine.

1. **Separar sessão de edição e interface gradualmente.** O [controlador principal do editor](../src/editor/EditorApp.cpp) tem 1.309 linhas e concentra documento, histórico, comandos, projeto, persistência e parte da interface. Extrair a sessão/documento e suas operações facilita aplicar as mesmas regras em botões, atalhos, biblioteca e recuperação. Isso prepara a T07 sem antecipar componentes ou parentesco.
2. **Unificar os mecanismos de gravação.** Há publicação temporária/atômica em vários módulos. Compartilhar essa infraestrutura e suas regras de erro reduz divergências; a coordenação de vários arquivos precisa continuar explícita.
3. **Reutilizar modelos já carregados.** O [carregador de cena](../src/engine/SceneRenderer.cpp) cria um novo conjunto de recursos a cada carregamento; inserção e desfazer/refazer podem recarregar modelos já disponíveis. Um cache com invalidação controlada é uma melhoria relevante. Medir uma cena representativa antes de definir metas; não foi comprovado um problema de FPS nesta revisão.
4. **Reduzir trabalho síncrono na interface.** A [varredura da biblioteca](../src/editor/ProjectBrowser.cpp), importação/assinatura de GLB e [serialização da recuperação](../src/editor/RecoveryStore.cpp) executam trabalho de disco/CPU no fluxo atual. Acrescentar medição, progresso e trabalho incremental/assíncrono conforme o custo observado, mantendo operações de GPU no contexto adequado.
5. **Melhorar criação e orientação.** Nome do projeto, pasta escolhida e caminho final explícitos; indicar cena salva/pendente, última cópia de recuperação e recurso ausente. Distinguir cancelamento de erro do [seletor nativo](../src/editor/NativeFileDialog.cpp), que atualmente retorna um caminho vazio em ambos os casos.
6. **Padronizar apresentação e busca.** Manter a interface discreta, com rótulos/acentos coerentes, dicas curtas e resumo de erro legível com detalhes técnicos disponíveis. A busca da biblioteca já trata acentos portugueses; recentes e mensagens devem ter comportamento consistente.
7. **Evoluir a gestão de recursos com referências preservadas.** Abrir no Explorador, copiar caminho, importar em lote e localizar um recurso ausente são melhorias úteis. Miniaturas e organização visual podem vir depois. Mover/renomear/excluir recursos exige atualizar referências; não oferecer essas ações como simples operações de arquivos.
8. **Ampliar os testes relevantes.** Incorporar regressões dos cinco problemas; testar ao menos um fluxo real do seletor nativo, abertura/salvamento após projeto movido, falhas de disco e desempenho de uma cena de referência. Reaproveitar os testes atuais como proteção do comportamento existente.

## Ordem recomendada antes da Etapa B

1. **Consolidar a persistência compartilhada de T02/T05/T06:** proteção dos destinos, salvamento conjunto e controle de conflito de escrita. Esses três pontos são os prioritários para segurança dos dados.
2. **Consolidar as trocas e os recentes da T05:** decisão de descarte consistente em falha/cancelamento e atualização entre janelas.
3. **Fechar a validação da T06 com essas regressões:** repetir restauração → salvar → reabrir → exportar, incluindo falhas e preservação de originais/cópias.
4. **Aplicar ajustes pequenos de uso da T04/T05 e medir carregamento.** Planejar extrações de código de modo incremental. Melhorias maiores de conveniência podem ser agendadas separadamente.
5. **Retomar a sequência principal:** T07 — Seleção múltipla e controle dos objetos; T08 — Hierarquia e parentesco; T09 — Objetos com componentes configuráveis.

Essa foi a ordem proposta na revisão original. O usuário autorizou sua execução antes da T07; a consolidação foi vinculada à T06, incluindo os fluxos compartilhados, sem renumerar tarefas ou alterar aprovações anteriores.


## Consolidação executada — versão 0.26.0

**Validação posterior:** o usuário autorizou o avanço para T07. A consolidação da T06 foi aprovada; o andamento atual está no [plano de tarefas](tarefas.md). O estado abaixo registra a entrega original.

**Estado: Aguardando validação do usuário (T06).** A sequência de correções foi cumprida: segurança do salvamento → trocas/recentes → regressões da recuperação → ajustes pequenos de uso e medição local. A Etapa B não foi iniciada.

| Achado da revisão | Resultado implementado | Evidência de regressão |
|---|---|---|
| 1. Destino indevido | Validação central de tipo/função, pastas reservadas, arquivos de origem e equivalência de caminhos. | Catálogo preservado após Salvar como pela interface; testes de manifesto, modelo, fonte, recuperação, configuração, caixa e hardlink. |
| 2. Salvamento parcial | Preparação de cena/projeto, cópias anteriores e restauração se uma publicação falhar; limpeza dos recursos exclusivos da tentativa. | Bloqueio real do manifesto e da cena no Windows; originais conferidos byte a byte, incluindo falha da cena após publicar o manifesto. |
| 3. Escrita obsoleta | Revisões por conteúdo e trava exclusiva durante operações de escrita. Recuperação carrega as revisões originais. | Duas sessões independentes, alteração externa após checkpoint, nova tentativa após liberar trava e resgate via Salvar como. |
| 4. Descarte inconsistente | Metadados só são substituídos quando a cena/projeto de destino é aceito; cancelamento preserva todo o contexto. | Abertura de cena/projeto inválida, seletor cancelado e Nova cena cancelada conservam título, dados pendentes e recuperação. |
| 5. Recentes obsoletos | Reler/mesclar/alterar/gravar sob trava curta. | A/B/C preservados entre sessões; remoção por uma lista antiga não perde a inclusão de outra. |

A solução do item 3 permite várias janelas, com trava curta por operação e rejeição de versões obsoletas, em vez de reservar todo o projeto a uma janela por sessão. Em conflito de manifesto, Salvar como cria uma cópia independente da cena; não substitui as configurações mais recentes nem descarta as pendentes. A interface informa o destino e mantém a recuperação.

Infraestrutura extraída para [EditorPersistence](../src/editor/EditorPersistence.cpp); as regras são exercitadas em [PersistenceTests](../tests/PersistenceTests.cpp), [RecoveryTests](../tests/RecoveryTests.cpp) e [EditorWorkflowTests](../tests/EditorWorkflowTests.cpp). Renomear, definir cena inicial e importar/inserir pela biblioteca também participam da proteção de escrita do editor. Os arquivos individuais continuam publicados atomicamente; o mecanismo coordenado reverte falhas detectadas, mas não é uma transação durável contra qualquer interrupção de energia entre arquivos. Um diário de reconciliação permanece uma evolução possível.

**Ajustes adicionais:** busca com maiúsculas/minúsculas portuguesas compartilhada entre biblioteca, recentes e mensagens; seletor nativo distingue cancelamento de falha e informa o código do Windows. A extração da persistência reduz responsabilidades do controlador sem antecipar seleção múltipla/componentes.

**Validação:** 304 verificações passaram em 13 grupos, sendo 237 sem GPU e 67 fluxos gráficos. São 24 regressões adicionais sobre a base revisada. Incluem recuperar → salvar → reabrir → exportar e recuperação antiga sem revisão. Só o seletor nativo é substituído nos testes gráficos; o diálogo do Windows e sua falha específica não receberam nova verificação manual. Uma instabilidade de foco na preparação de uma busca do teste gráfico foi corrigida limpando o campo ativo antes de alterar seu texto; a execução com capturas passou depois do ajuste.

Capturas de conflito, recuperação e abertura em 1100×700 foram inspecionadas. O executável publicado abriu início, demonstração, simulação e projeto recuperado a partir de outra pasta; o pacote exportado da edição recuperada executou 12 quadros com o runtime real. Editor e pacote não registraram avisos/erros nesses ensaios. A ilha também iniciou com sucesso, mantendo dois avisos de glifos da fonte já existentes. Hash do editor publicado corresponde à compilação, e preferências/recuperações pessoais foram comparadas recursivamente sem alterações.

**Medição local de referência:** cinco chamadas de carregamento de uma cena sintética com 1.000 instâncias compartilhando um GLB primitivo: mediana **0,73 ms**, mínimo **0,64 ms**, máximo **0,98 ms** nesta máquina. Mede a chamada de carregamento, não desenho/FPS; não representa mil modelos distintos ou um projeto com texturas grandes. A medição é emitida pelo modo de capturas dos testes e serve como referência, sem limiar artificial de aprovação. Não há evidência suficiente aqui para justificar uma reescrita assíncrona ou prometer ganho de desempenho.

**Evoluções maiores mantidas no planejamento:** cache de recursos com invalidação e medição em cenários reais, progresso/trabalho incremental, assistente próprio de criação de projeto, importação em lote, localizar recursos ausentes, miniaturas, preferências/retenção de recuperação e diário de publicação. Não foram misturadas à correção de segurança. Próximas tarefas principais após validação: T07, T08 e T09.
