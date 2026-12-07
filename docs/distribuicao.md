# Compilação e distribuição — T24 / 0.47.0

Abra um projeto e use **Distribuir**, na barra superior, ou **Cena → Compilar e distribuir jogo**. A interface tem três abas: **Jogo**, **Compilação** e **Progresso / Log**.

## Configurar o jogo

Na aba Jogo, defina título e versão e, opcionalmente, selecione um **PNG quadrado** como ícone. O PNG é copiado para os recursos do projeto; pode remover a imagem original sem quebrar a configuração. Imagens de até 4096 × 4096 são convertidas para 256 × 256 no pacote. O ícone aparece tanto na janela como no executável do Windows; título/versão também constam nos metadados do executável.

**Salvar configurações** salva a cena atual, o manifesto do projeto e as opções de distribuição. O título/versão continuam sendo os mesmos do menu Projeto. A identidade do projeto e sua biblioteca de partidas são preservadas. Uma versão textual é mantida nos metadados; os primeiros componentes numéricos formam a versão numérica do Windows.

## Compilar

Na aba Compilação, confira a pasta do código-fonte da engine e escolha **Release** (distribuição) ou **Debug** (diagnóstico). **Localizar código-fonte** seleciona o arquivo CMakeLists.txt da raiz. As ferramentas CMake, Ninja e LLVM-MinGW são localizadas na pasta de ferramentas dessa engine.

Se ainda não instalou as ferramentas de desenvolvimento, execute [setup.ps1](../scripts/setup.ps1) uma vez. A primeira configuração poderá baixar as dependências fixadas pelo projeto. A janela informa ferramentas ausentes; não instala programas automaticamente.

- **Compilar runtime:** configura o CMake, compila o alvo C++ do jogo, valida executável/contrato/licenças e publica uma cópia privada no projeto.
- **Compilar e gerar jogo:** faz a compilação e gera a distribuição solicitada com o resultado novo.
- **Gerar com runtime atual:** reutiliza a última compilação validada do projeto, ou o runtime compatível que acompanha o editor. Não exige compilador nessa operação. A configuração Release/Debug vale para a próxima compilação; reutilizar não altera a configuração do binário existente.

A cena e as configurações são salvas antes de iniciar. Escolha sempre uma pasta de saída **nova**. O destino existente é recusado, preservando versões já distribuídas. O pacote inclui as áreas conectadas, recursos de execução, interface, áudio, ícone, instruções e licenças.

Compilar o runtime atualiza o jogo que será distribuído. Não troca o editor que está aberto nem injeta C++ novo no modo Testar desse processo. Alterações no próprio editor ainda exigem sua recompilação/reabertura pelo fluxo de desenvolvimento. Se mudar a versão ou os formatos da engine no código, recompile também o editor para manter a compatibilidade.

## Acompanhar e cancelar

A aba Progresso / Log mostra etapa, progresso estimado e saída do CMake/Ninja/compilador. **Copiar log** copia o trecho exibido; o arquivo do log fica indicado na tela. O trecho em memória é limitado a 128 KiB; o log em disco a aproximadamente 32 MiB.

Durante a operação, a janela continua desenhando. Os controles de projeto ficam protegidos pelo painel modal. **Cancelar operação** encerra apenas a árvore de processos que essa operação criou. Na cópia/exportação, o cancelamento é cooperativo, entre etapas e cenas. Fechar a janela durante uma operação solicita cancelamento e aguarda a finalização antes de fechar.

Falha/cancelamento não substitui o registro da última compilação validada nem as distribuições anteriores. Logs e pastas privadas do ensaio permanecem para diagnóstico; não há limpeza automática das compilações anteriores. Outro editor ou script que já esteja compilando a mesma configuração impede uma segunda compilação concorrente.

Antes da exportação, a validação gráfica de modelos ocorre no contexto do editor. Essa preparação ainda pode ocupar a interface por um breve período; a compilação e a cópia do pacote ocorrem no trabalho em segundo plano. Não há porcentagem de tempo restante garantida.

## Dados gravados

- Manifesto de projeto: título, versão, identidade e cena inicial, sem novo formato obrigatório de projeto.
- Configurações de desenvolvimento: `.engine/build-settings.json`, formato próprio v1, com origem da engine, Release/Debug e caminho relativo do ícone. A origem da engine é local à máquina de desenvolvimento; pode ser alterada após mover o projeto.
- Compilações/logs: `.engine/builds/<id>/`, com cópia validada em `Runtime/`.
- Compilação ativa: `.engine/compiled-runtime.json`, formato próprio v1, publicado apenas após sucesso de toda a operação solicitada. Caminhos fora das pastas privadas são recusados.
- Cache C++ compartilhado: `build/Release` ou `build/Debug` da origem da engine. A interface usa a mesma trava de compilação dos scripts.

O programa distribuído não precisa desses arquivos de desenvolvimento. Copie/mova a **pasta inteira** do jogo e abra seu executável. A máquina de destino não precisa de CMake, compilador ou Python. A instalação limpa de Windows será verificada na T27.

## Verificação desta entrega

**T24 — Concluída**, aprovada pelo avanço solicitado para T25. Esta seção preserva as evidências da entrega 0.47.0; a versão atual e a inspeção estão no [guia T25](desempenho.md). Suíte geral: **987 verificações em 40 grupos**, incluindo **184 fluxos gráficos**, todas aprovadas em 114,71 s. A tarefa acrescenta 26 verificações de serviço/processos e seis fluxos de interface. [Testes de serviço](../tests/DistributionBuildTests.cpp), [fluxos gráficos](../tests/DistributionWorkflows.inl).

Ensaios de processo usam um executável auxiliar para verificar argumentos Unicode, captura de erros e encerramento dos descendentes. Ensaios de falha do compilador usam uma ferramenta simulada. Um fluxo separado de compilação real usa CMake, Ninja e clang da própria engine, através do painel do editor: força uma recompilação alterando temporariamente a data do fonte do runtime, restaura essa data e confere publicação/exportação; **1/1 aprovado**. Isso não equivale a compilar em uma instalação limpa.

Os executáveis 0.47.0 foram publicados e seus hashes, contrato e seis licenças conferidos. Editor publicado por 240 quadros, ilha por 12 e pacote externo por 240 passaram. O pacote externo usa título/versão/ícone próprios, caminho com acentos e caracteres japoneses, diretório de trabalho externo e PATH restrito ao Windows. Esse ensaio encontrou e levou à correção da inicialização da leitura Unicode do ícone no runtime. A recompilação/publicação e todos esses ensaios externos foram repetidos após a correção; a suíte geral acima foi executada antes dela.

As evidências locais estão em [.cache/t24](../.cache/t24). A validação humana da interface e a execução em outra instalação Windows continuam pendentes. Próximas tarefas: T25 — Desempenho e ferramentas de inspeção; T26 — Compatibilidade, robustez e documentação; T27 — Validação integrada da engine 1.0.
