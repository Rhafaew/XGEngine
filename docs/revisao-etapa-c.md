# Revisão da Etapa C — Aparência, personagens, física e ambiente

**Data:** 18/11/2026. **Base:** 0.39.0, T11–T18. **Correção publicada:** 0.39.1, seletor de arquivos compartilhado de T11/T13.

A etapa fornece a base prevista para pequenos ambientes exploráveis: materiais, iluminação, personagens animados, colisão real, corpos/gatilhos, terreno, água e áudio. O principal ganho estrutural é usar os mesmos dados e renderização no editor e no runtime, mantendo a simulação separada da autoria. Ainda recomendo uma consolidação antes da T19: os testes de revisão confirmaram lacunas de caminhos Unicode, proteção da importação de áudio e diagnóstico de dependências. Também demonstraram uma limitação relevante na disputa pelas vozes de áudio.

**Escopo desta entrega:** revisar e recomendar melhorias; corrigir o erro solicitado ao clicar em Importar personagem GLB/Importar textura PNG. As demais recomendações abaixo **não foram implementadas automaticamente**. T19 não foi iniciada. T18 foi aprovada pelo encerramento da Etapa C; o estado da correção de integração T11/T13 é **Aguardando validação** no [plano de tarefas](tarefas.md).

## Verificação e seus limites

- Leitura dos recursos, painéis e consumidores de T11–T18, incluindo histórico, recuperação, formatos, prefabs, reimportação, simulação e exportação.
- **735 verificações existentes passaram novamente em 30 grupos**: 551 sem GPU, 145 fluxos gráficos, 38 ensaios GPU e uma integração WASAPI real em silêncio.
- **14 novos casos do diálogo nativo passaram**, elevando a suíte para **749 verificações em 31 grupos**. Exercitam os parâmetros do backend de produção e o diálogo real do Windows: pastas existentes/ausentes, separadores, seleção/cancelamento, filtros, extensões, caminhos com acentos e preservação da pasta de trabalho. Um hook de teste escolhe ou cancela; não substitui o resultado da API. Fixtures nativas ficam em uma pasta própria no workspace.
- Uma comparação com o backend anterior recusou os dois casos de pasta de importação no contrato de parâmetros. Isso comprova a lacuna de preparação; o código 12290 específico foi fornecido pelo usuário, não contabilizado como uma nova reprodução idêntica dessa comparação.
- O mesmo backend, sem hooks de teste, foi exercitado pela interface real do Windows com a habilidade [computer-use](C:/Users/rhafa/.codex/plugins/cache/openai-bundled/computer-use/26.1111.21308/skills/computer-use/SKILL.md): seleção do manequim GLB e de uma textura PNG, com retorno dos dois caminhos e pasta de trabalho preservada. Os testes de widgets do editor continuam substituindo somente a escolha nativa; não confundir as duas camadas de verificação.
- Ensaios adicionais em [arquivos próprios da revisão](../.cache/revisao-etapa-c/review-probes.log) reproduziram os pontos descritos abaixo. Não entram na contagem da suíte oficial e não são correções desses pontos.
- Projeto integrado de ensaio combinou material PNG, iluminação/sombras, personagem GLB, corpo dinâmico, terreno, água e áudio. Abriu no editor e executou **240 quadros em Testar**; exportação real foi copiada para uma pasta temporária fora do projeto e executou **12 e 240 quadros**. Capturas inspecionadas; logs dessa cena sem avisos/erros. Publicação, hashes, licenças e preferências conferidos. Ilha original manteve somente os dois avisos anteriores de glifos. [Registro da entrega](tarefas.md#revisão-da-etapa-c--entrega-0391) e [resumo local dos ensaios](../.cache/revisao-etapa-c/smoke-summary.log).

Não houve nova exportação manual dentro do Blender, avaliação auditiva humana, instalação limpa do Windows, ensaio de hardware alternativo ou medição completa de FPS/memória. Testes de posição/ossos não substituem a avaliação humana da naturalidade da animação. A ilha antiga continua separada das cenas editáveis nos pontos já documentados, como coleta, inventário e saves de progresso.

## Correção entregue — seletores de T11/T13

O [backend anterior](../src/editor/NativeFileDialog.cpp) copiava o caminho inicial inteiro para `lpstrFile`. Os botões de [personagem](../src/editor/CharacterPanel.cpp) e [textura](../src/editor/MaterialPanel.cpp) fornecem pastas de importação, que podem ainda não existir e podem conter separadores mistos. Essa pasta era tratada como nome de arquivo. O erro **12290 / 0x3002 / FNERR_INVALIDFILENAME** significa nome inválido, conforme a [documentação da Microsoft](https://learn.microsoft.com/en-us/windows/win32/api/commdlg/nf-commdlg-commdlgextendederror).

A correção separa pasta inicial de nome sugerido, usa `lpstrInitialDir`, normaliza o caminho para o Windows e procura o ancestral existente quando Assets/Characters ou Assets/Textures ainda não existe. Abrir/cancelar não cria essas pastas. Filtros, títulos e extensões passam por um único `switch`, incluindo a remoção de um ramo duplicado e inacessível no caso de áudio. Cancelar continua retornando uma escolha vazia.

O ensaio nativo inicial também confirmou que depender apenas de `OFN_NOCHANGEDIR` não preservava a pasta de trabalho. A API de abertura pode ignorar essa flag — comportamento explicitado pela [Microsoft](https://learn.microsoft.com/en-us/windows/win32/api/commdlg/ns-commdlg-openfilenamew). O backend agora restaura a pasta explicitamente após sucesso, cancelamento ou erro do seletor. A aplicação continua responsável por gravar arquivos; o seletor apenas devolve o destino.

**Para validar:** abrir um projeto novo e importar um personagem e uma textura antes de criar manualmente as pastas de recursos. Repetir depois que elas existirem; cancelar uma escolha; conferir Salvar como e Exportar. Importar um arquivo válido de uma pasta sem acentos evita, por enquanto, a lacuna Unicode distinta abaixo.

## Pendências confirmadas

### 1. Alta — um PNG válido falha quando o caminho contém acentos

**Ensaio:** copiar o mesmo PNG de 2048×2048 para três pastas próprias, uma ASCII, outra chamada `Texturas Ação` e outra com um caractere CJK. Chamar a função de produção [validateTextureImage](../src/engine/SceneMaterials.cpp).

**Resultado:** a cópia ASCII é decodificada normalmente. As cópias Unicode falham ao abrir o arquivo e a aplicação informa que não conseguiu decodificar a textura. Não é corrupção do PNG: são cópias dos mesmos bytes. Essa falha é distinta do erro 12290 corrigido no seletor.

**Causa observada:** a pré-validação usa `std::filesystem`/streams, mas a decodificação chama `LoadImage` com uma string UTF-8; a camada atual de arquivos do raylib usa `fopen`. Nesta configuração do Windows, essas rotas não interpretam o caminho da mesma forma. Carregamento de modelos/personagens também passa por APIs de arquivo do raylib e deve ser incluído na correção; a reprodução direta desta revisão foi de PNG, não de todos os tipos de GLB.

**Correção recomendada — T11/T13 e infraestrutura de recursos:** definir uma rota de leitura Unicode consistente, por exemplo callbacks de arquivo da engine ou leitura por `std::filesystem::u8path` seguida de decodificação em memória. Aplicar na importação, carregamento da cena, prévia e runtime. Preservar limites de tamanho e validação; não trocar a mensagem de erro como única solução.

**Aceite:** importar, salvar/reabrir e exportar de pastas com `Ação`, espaços e caracteres fora da página de códigos local; repetir para PNG, GLB estático e personagem. Bytes e aparência devem ser os mesmos; falhas reais continuam diagnosticadas sem substituir dados anteriores.

### 2. Média — importação de WAV pode gravar fora do projeto por uma junção

**Ensaio:** em um projeto de teste, criar Assets/Audio como junção para outra pasta também pertencente à revisão, mas fora da raiz desse projeto. Chamar [importAudio](../src/engine/SceneAudio.cpp) com um WAV válido.

**Resultado:** o arquivo é gravado no destino da junção. A verificação de produção `pathInside(imported, project)` retorna **false**. Nenhum arquivo do usuário fora da área de ensaio foi usado.

**Causa:** essa importação cria e percorre a pasta sem a mesma conferência de destino usada nas importações de personagem/textura. A gravação por estágio e a verificação SHA já ajudam na integridade; falta consistência na fronteira do projeto e na coordenação entre editores.

**Correção recomendada — T18:** verificar a localização resolvida da pasta e dos destinos antes de criar/copiar, rejeitar links/junções que saiam da raiz e usar a política de trava/publicação já empregada nos outros importadores. Reaproveitamento por hash não deve aceitar um destino redirecionado indevidamente.

**Aceite:** junção externa é recusada sem criar WAV ou temporário fora do projeto; pasta comum mantém reutilização por conteúdo, nomes distintos e preservação em falha. Exercitar duas importações concorrentes sem sobrescrita silenciosa.

### 3. Média — o painel de recursos omite dependências ausentes da Etapa C

**Ensaio:** salvar uma cena válida com modelo estático presente, textura atribuída ausente, personagem ausente e um som de ação ausente; consultar [ProjectBrowser::details](../src/editor/ProjectBrowser.cpp).

**Resultado:** o painel informa um recurso e **zero ausentes**, sem erro, embora os três arquivos da Etapa C estejam ausentes. O contador percorre somente a lista de modelos estáticos. Outros consumidores detectam falhas posteriormente, mas essa informação não chega ao diagnóstico da biblioteca.

**Correção recomendada — integração T01/T11/T13/T18:** centralizar a coleta de dependências da cena, incluindo materiais locais/compartilhados, personagem, áudio e bases de prefabs. Usar essa lista nos detalhes, pré-validação e exportação, com tipo, objeto/propriedade e caminho do recurso. Não remover referências ou arquivos automaticamente.

**Aceite:** a cena do ensaio aponta os três ausentes e identifica suas origens; referências repetidas são contadas com regra clara. Acrescentar relocalização controlada posteriormente, preservando identidade e histórico.

## Limitação de áudio demonstrada

### Média — fontes inaudíveis disputam vozes e podem apagar uma fonte próxima

**Ensaio:** iniciar um loop próximo e depois 32 loops a aproximadamente 1.000 m, todos fora de seu alcance de 20 m. Misturar uma amostra com o [mixer atual](../src/engine/SceneAudio.cpp).

**Resultado:** há 32 vozes ativas e a saída é **0,0**. O loop próximo foi substituído, apesar de os outros serem inaudíveis. A [sessão](../src/game/SceneSession.cpp) mantém o identificador da voz substituída e apenas atualiza sua posição; não a reativa quando uma voz fica livre.

O limite de 32 vozes e a substituição da mais antiga já são documentados. Portanto, este é um efeito confirmado da política atual, não uma nova alegação de descumprimento desse limite. Ainda assim, afeta a utilidade das 64 fontes permitidas por cena e os futuros sons disparados por eventos.

**Melhoria recomendada — T18:** priorizar audibilidade e sons do jogador/eventos, reservar ou ponderar vozes, e manter fontes lógicas separadas das vozes físicas. Fontes virtuais devem poder voltar a tocar. Definir explicitamente se o cursor de um loop avança enquanto virtualizado. Manter arquivos e alocações grandes fora da thread de áudio.

**Aceite:** a fonte próxima continua audível no ensaio; aproximar outra fonte permite ouvi-la; passos/eventos não eliminam permanentemente o ambiente. Conferir o comportamento com 64 fontes, pausa, reinício e mudança de cena quando a T20 existir.

## Avaliação de T11–T18

| Tarefa | Recursos e ferramentas conferidos | Avaliação e evolução recomendada |
|---|---|---|
| **T11 — Materiais e texturas** | Materiais por parte da malha, recurso compartilhado/ajuste local, cor, PNG, repetição, rugosidade/metalicidade, duplicação/restauração, persistência/prefabs/exportação e shader comum. | A distinção entre compartilhado e local evita alterar instâncias por acidente. Corrigido o seletor; priorizar Unicode e diagnóstico de dependências. Depois: miniaturas, nomes legíveis, textura normal/ORM e tratamento de transparência. O renderizador atual é uma aproximação, sem um pipeline PBR completo; isso é limite conhecido, não erro novo. |
| **T12 — Iluminação e sombras** | Sol/ambiente, cores/intensidade, até 16 luzes pontuais, alcance, sombra direcional com qualidade/distância/bias, normais sob escala não uniforme e renderização do personagem. | Base consistente entre editor e runtime. Melhorar predefinições de iluminação e explicação visual de bias/alcance; depois exposição/tonemapping e qualidade de materiais. Sombras de luzes pontuais e iluminação indireta não existem ainda. Medir custo antes de aumentar o orçamento. |
| **T13 — Personagens e animação** | GLB humanoide, geração do recurso embutido, seis estados/clips/ritmos, transições, proporção/orientação, prévia livre, IK/apoio dos pés e adaptação procedural de natação. | Corrigida a abertura do seletor compartilhado. Contrato de recurso e validações são bons para a primeira versão; ainda não é um importador genérico de FBX/qualquer rig. Priorizar caminhos Unicode e um ensaio real completo do fluxo Blender. Para naturalidade: clip dedicado de natação, marcadores de contato, transições e revisão humana de viradas/inclinações. |
| **T14 — Colisão real** | Jolt fixado por versão/hash, cápsula do personagem, caixas legadas/orientadas, malha estática, rampas, degraus, teto, salto/queda, câmera, apoio e formas de depuração. | A superfície física real resolve a principal limitação das AABBs. Os testes existentes cobrem taxas de quadros e obstáculos. Melhorar mensagens de formas inválidas e destacar divergência entre volume escolhido e desenho; simplificar malhas de colisão complexas antes de mundos maiores. |
| **T15 — Corpos, gatilhos e camadas** | Caixas dinâmicas, massa/gravidade/atrito/quique/amortecimento/velocidade, rotação, interação com o jogador, máscaras bilaterais, sensores, eventos limitados e painel F3. | Simulação permanece separada da autoria e reinicia corretamente. A próxima etapa precisa consumir eventos por IDs estáveis, com fila e validação de destinos. Corpos cinemáticos/juntas ainda faltam: portas articuladas e plataformas móveis exigem esse escopo, não apenas mudar a transformação visual. |
| **T16 — Terreno** | Grade/altura/origem, elevar/abaixar/suavizar/pintar, raio/intensidade, oclusão do pincel, cancelamento e undo por gesto, colisão e exportação. | Funciona como terreno de alturas, com pintura por vértice. Pintura já evita reconstruir a colisão, mas o desenho recria a malha inteira quando muda a assinatura. Medir e depois atualizar buffers por região/cor. Texturas por camada, heightmaps e LOD ficam para evolução; cavernas não cabem nessa representação. |
| **T17 — Água e ambiente** | Área/nível/limites, cores/ondas/espuma, margem/fundo, histerese rasa/natação, flutuação, colisão submersa, overlay, árvores/rochas reutilizáveis e exportação. | Integração coerente da margem com o controlador, sem impor paredes invisíveis ou objetivos. Ondas são visuais; caixas dinâmicas ainda afundam e não há correntes/mergulho controlado. Melhorar margens/materiais e natação antes de ampliar para hidrodinâmica. Vegetação precisa medição/instancing ao crescer, não apenas mais objetos. |
| **T18 — Áudio** | WAV PCM16 validado, biblioteca/prévia, fontes posicionais/loops, volume, ações/superfícies, mixer contínuo sincronizado, pausa/reinício, dispositivo sob demanda e pacote portátil. | A base é útil e evita carregar arquivos na thread sonora. Consolidar proteção de importação, dependências e política de vozes. Depois: variações de passos, ligação por marcadores, volume por categorias e preferência persistente. Música longa, oclusão, reverberação e Doppler continuam fora da entrega atual. |

## Integração e manutenção

**Preservar a separação entre autoria e simulação.** Documento, recursos e configuração pertencem ao editor; poses de corpos, eventos, estado do personagem e vozes pertencem à sessão. Essa divisão é a base correta para T19–T22. Persistência atual é de projeto/cena; saves de progresso ainda são T22.

**Unificar infraestrutura de recursos.** Há boas validações e cópias portáteis, mas PNG, personagem, GLB e áudio seguem rotas diferentes de leitura, trava, destino e diagnóstico. As falhas confirmadas mostram o custo dessa divergência. Um serviço comum deve cuidar de caminho/identidade/integridade/publicação; validadores de cada formato continuam específicos. Não é necessário reescrever a engine em ECS.

**Conter o crescimento do inspetor.** A soma de componentes, materiais, personagem, terreno, água e áudio torna o painel longo. Melhorar agrupamento por Objeto/Cena/Jogador, busca de propriedades, explicação de campos indisponíveis e indicação de alterações locais. Preservar os atalhos e uma ação por gesto de desfazer.

**Medir antes de otimizar.** Grafo e consultas de prefab são reconstruídos em vários consumidores; histórico guarda documentos completos; terreno alterado recria buffers. Esses são candidatos por leitura do código, não uma medição de gargalo nesta revisão. Definir cenas pequenas/médias, medir tempo de quadro/edição, carregamento, memória e custo de sombras/física/áudio. A T25 continua sendo a tarefa de desempenho; não antecipar uma reescrita sem evidência.

**Dar um caminho de demonstração único.** Manter projetos pequenos por funcionalidade para regressão, mas também uma cena integrada para verificar aparência, física, água, áudio e distribuição juntos. A demonstração não precisa de missão, contador de itens ou condição de vitória.

## Ordem recomendada antes da T19

| Ordem | Trabalho | Resultado verificável |
|---|---|---|
| **1 — Entregue** | Corrigir seletores T11/T13 e fechar a lacuna de teste nativo. | Ambos abrem e devolvem arquivos; cancelar/pastas ausentes/caminhos normais não quebram o editor nem alteram a pasta de trabalho. |
| **2** | Uniformizar leitura Unicode de recursos, T11/T13. | O mesmo projeto importa, reabre e executa em caminhos com acentos e outros alfabetos. |
| **3** | Consolidar destino/trava/publicação da importação de áudio, T18. | Nenhuma escrita fora da raiz por redirecionamento; importações simultâneas preservam integridade. |
| **4** | Centralizar dependências e diagnósticos da Etapa C. | A cena com três dependências ausentes mostra os três problemas antes de Testar/Exportar. |
| **5** | Melhorar prioridade/virtualização de vozes, T18. | Sons próximos e ações continuam audíveis sob pressão de fontes distantes. |
| **6** | Validar a consolidação em cena integrada e pelo fluxo real Blender → importação → edição → exportação. | O pacote preserva recursos, aparência e comportamento; registrar separadamente o que foi automático e o que foi observado manualmente. |

Depois dessa consolidação, iniciar a **T19** mediante orientação do usuário. Minha recomendação é começar com **componentes de comportamento prontos e eventos tipados**, como uma alavanca que acende uma luz e toca um som: destinos por ID, ações validadas e execução limitada por quadro. Isso aproveita a base atual e testa o sistema de eventos sem depender imediatamente de uma linguagem de scripts. Uma porta com colisão móvel exige planejar também corpos cinemáticos. A decisão final desse contrato pertence à T19.

As próximas três tarefas numeradas permanecem **T19 — Comportamentos e eventos configuráveis; T20 — Transição entre cenas; T21 — Coleta e inventário nas cenas editáveis**. A revisão e a correção acima não iniciam essas tarefas nem renumeram o plano.
