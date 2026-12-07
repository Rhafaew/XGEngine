# Primeira Engine — Editor e laboratório 3D

Engine pequena em **C++17, raylib e Jolt**, com editor de cenas e runtime Windows. O objetivo é atender a jogos de diferentes gêneros; a implementação atual se concentra em cenas 3D de exploração. A versão de referência atual é **0.50.0**. Desde a 0.49.0, o projeto inclui [verificação, atualização e recuperação de projetos](docs/atualizacao-e-recuperacao.md): diagnósticos em segundo plano, cópia atualizada com identidade preservada, leitura de JSON sem descarte silencioso e gravação protegida. Inclui [desempenho e inspeção](docs/desempenho.md), [compilação/distribuição](docs/distribuicao.md) e a base T01–T25.

Abra [Editor.exe](Editor.exe) e escolha **Demonstração integrada** para experimentar o projeto atual. O [Jogar.exe da raiz](Jogar.exe) conserva a ilha experimental anterior. As cenas editáveis são testadas no editor ou no jogo exportado.

- [Início rápido](docs/inicio-rapido.md): criar, editar, testar, salvar e distribuir.
- [Demonstração integrada](assets/engine-demo/README.md): duas áreas, personagem, terreno, água, física, interações, áudio, bolsa e partidas, sem objetivo imposto.
- [Compilar e distribuir pela interface](docs/distribuicao.md).
- [Formatos e compatibilidade](docs/compatibilidade.md).
- [Verificar, atualizar em cópia e recuperar](docs/atualizacao-e-recuperacao.md).
- [Consolidação pré-E e validação](docs/consolidacao-pre-etapa-e.md), após a [revisão geral](docs/revisao-geral-pre-etapa-e.md).
- [Tarefas e ponto atual](docs/tarefas.md) — [Fase 3 — Evolução profissional](docs/tarefas.md#fase-3--evolução-profissional), com o estado e os critérios de aceite das 11 tarefas.
- [Validação integrada e kit portátil](docs/validacao-integrada.md): ciclo completo, progresso entre processos e teste externo.
- [Desempenho e inspeção](docs/desempenho.md): botão Inspeção/F7, colisões/F3 e [cena de referência](assets/performance-demo/Projeto.engine.json).

## Referências das entregas anteriores

Os exemplos abaixo mostram onde cada funcionalidade surgiu. Para a interface e as regras atuais, consulte o início rápido e a matriz de compatibilidade acima.

## Editor e Blender

Para comparar materiais, abra a **Oficina de materiais**, enquadre a amostra gravada e pressione **F7** na viewport. Em **Comparar materiais**, escolha **Normal** ou **ORM** e clique em **Executar comparação**. O painel mostra o original, a cena com o mapa desligado e uma repetição do original. Passe o mouse sobre as capturas para ampliá-las. A diferença entre as duas medições do original ajuda a interpretar pequenas variações de tempo.

Na cena Praia, abra **Propriedades → Áudio → Mixagem por grupo**. Marque **Solo** ao lado de **Passos** e use **Testar** para ouvir a caminhada e a corrida. Ao voltar ao editor, ajuste o ganho e desmarque Solo para comparar com o ambiente. Salve a cena antes de exportar. Os volumes de Ambiente, Passos e Interações acompanham a cena no pacote. Solo vale apenas no editor.

Em **Propriedades → Interface → Editar HUD em 2D**, clique no texto ou painel e arraste para reposicioná-lo. A lista **Elemento** também permite selecionar itens sobrepostos ou ocultos. Para posicionar o aviso de inventário, selecione **inventario**, escolha **Base direita** em **Âncora** e confira as margens em pixels nas prévias **16:9** e **4:3**. A âncora aproxima o elemento da borda escolhida; o arraste ajusta a distância. **Esc** cancela um arraste, **Ctrl+Z** desfaz e **Ctrl+Shift+Z** refaz. Feche o editor 2D e salve a cena para incluir o layout na distribuição.

Para editar uma instância de prefab, selecione o filho vinculado e abra **Propriedades → Prefab → Propriedade individual**. Escolha, por exemplo, **Luz | Intensidade**. **Reverter propriedade** recupera o valor da origem só nessa instância. **Aplicar propriedade na origem...** lista as instâncias vinculadas antes da confirmação. Use **Atualizar instância** nas outras cópias para receber o novo valor. Uma intensidade ajustada localmente é preservada mesmo que outro campo da mesma luz mude na origem. Salve a cena para conservar os ajustes e os vínculos. Desfazer atua na cena; a publicação escreve o arquivo do prefab.

Com uma cena aberta para edição, pressione **F3** ou escolha **Editar → Buscar comandos e componentes**. Digite **ponto de entrada**. **Criar objeto** insere um novo ponto na cena. **Adicionar componente** transforma o objeto selecionado em um ponto de entrada. Use **↑/↓** para escolher, **Enter** para executar e **Esc** para cancelar. **Ctrl+Z** desfaz a criação ou a adição em um passo. Durante **Testar**, F3 continua abrindo o diagnóstico de física.

Durante **Testar**, pressione **F9** para inspecionar a locomoção. Use **F10** para congelar ou retomar a simulação e **F11** para avançar 1/60 s enquanto ela está pausada. **Insert** arma uma pausa automática quando um tornozelo se desloca horizontalmente acima de 15 cm/s em dois quadros consecutivos com apoio. A leitura é um indício para investigar o deslizamento visual. O painel mostra o estado, a velocidade, o clipe (ou mistura do personagem integrado), a fase do ciclo e o apoio de cada pé. No laboratório de colisões, a rampa de 30° fica à esquerda do início.

Para reorganizar um GLB, PNG ou WAV, selecione o arquivo no navegador do projeto e clique em **Mover / renomear...**. A prévia lista as cenas, prefabs e demais referências afetadas. Informe o caminho relativo completo, incluindo o novo nome, dentro de uma pasta existente. Por exemplo, para mover e renomear uma textura, use `Assets/Terreno/Areia.png`. Salve as edições pendentes antes de aplicar. Modelos catalogados ficam na árvore `Assets/Models`.

Durante **Testar**, pressione **F6** para inspecionar comportamentos. Use **PgUp/PgDn** para escolher um objeto e **←/→** para percorrer suas ações da mais recente para as anteriores e voltar. Cada registro mostra o evento, a regra, a condição avaliada, o estado anterior, o alvo e o resultado. Por exemplo, na demonstração de interações, acione o interruptor duas vezes rapidamente e confira o motivo da segunda recusa. O histórico é temporário e contém até 128 registros por cena.

Com um projeto aberto, use **Projeto → Controles do jogo** para escolher uma tecla ou botão do mouse para cada ação. Por exemplo, em **Interagir**, escolha **F** e clique em **Salvar controles**. O salvamento inclui as edições pendentes da cena. Ao usar **Testar**, aproxime-se de um item e confira o aviso **[F] Coletar**. O jogo exportado usa a mesma configuração. Opções ocupadas aparecem desabilitadas. **Restaurar controles padrão** permite voltar ao esquema original.

Na **T23**, abra a [demonstração de interface](assets/interface-demo/Projeto.engine.json) no [Editor.exe](Editor.exe) e selecione a aba **Interface**. Ative a prévia do HUD; ajuste tema/escala e textos/painéis por âncora. Textos como `Bolsa {used}/{capacity}` acompanham os dados do jogo. Em **Menus e inventário**, edite títulos/rótulos e reorganize ações com Subir/Descer. **F5** testa; **F8** abre o menu. **Tab → setas/Enter** permite mover/trocar itens, além do mouse. A configuração acompanha salvar/reabrir e exportar. [Roteiro e limites](assets/interface-demo/README.md).

Na **T22**, abra a [demonstração de partidas](assets/progress-demo/Projeto.engine.json) no [Editor.exe](Editor.exe), pressione **F5**, colete com **E** e viaje pelo portal. **F8 → Salvar partida** grava o progresso; pare/reabra o teste e use **F8 → Carregar partida**. **Novo jogo** e **Salvar como nova partida** preservam os saves anteriores; **Delete** na lista permite excluir com confirmação. No jogo exportado, **Esc/F8** abre/fecha o menu. Salvamento explícito, sem auto-save ao sair; Testar e jogo distribuído usam bibliotecas separadas. Mudanças no conteúdo podem tornar saves anteriores incompatíveis, mantendo os arquivos. [Roteiro e limites](assets/progress-demo/README.md), [guia completo](docs/editor.md#t22--salvamentos-de-progresso-do-projeto).

**T04 — Nova organização:** use as abas **Objeto / Cena / Ambiente / Jogador / Áudio** à direita. Materiais/física ficam em Objeto; terreno/água/luz em Ambiente; personagem em Jogador. No topo, **Cena** reúne os comandos de arquivo/exportação e **Editar** reúne desfazer/refazer; Salvar e Testar continuam diretos. A biblioteca alterna Lista/Miniaturas e a janela restaura tamanho/posição/maximização. [Guia e mapa das ferramentas](docs/editor.md#t04--interface-reorganizada--0400). T04 aprovada; Etapa D iniciada pela T19.

Na **T20**, abra [Praia e Floresta](assets/travel-demo/Projeto.engine.json) no [Editor.exe](Editor.exe), use **F5** e **E** no portal para ir e voltar. Configure **Trocar cena** nas ações do comportamento e crie **Pontos de entrada** pelo menu Cena. As áreas conectadas acompanham a exportação. Câmera, volume e mecanismos continuam durante a sessão; progresso em disco está disponível desde a T22. [Guia e limites](docs/editor.md#t20--transição-entre-cenas).

Na **T19**, abra o [laboratório de interações](assets/behavior-demo/Projeto.engine.json) pelo [Editor.exe](Editor.exe). **F5** testa, **E** alterna a luz à frente e **F6** mostra eventos; entre/saia da área azul à esquerda para testar o gatilho. Configure regras em **Objeto → Componentes → Comportamento** ou use **Adicionar → Adicionar exemplo de mecanismo**. [Guia, diagnóstico e limites](docs/editor.md#t19--comportamentos-e-eventos-configuráveis).

Na **T18**, abra a [paisagem sonora](assets/audio-demo/Projeto.engine.json) pelo [Editor.exe](Editor.exe) e pressione **F5**. Na aba **Áudio**, configure sons de ações ou crie uma fonte posicional. Importe WAVs e use **Ouvir/Parar** para a prévia manual. No jogo exportado, **F4** abre o volume; **−/+** ajustam e **M** silencia. Os sons da demonstração são provisórios e sintetizados. [Guia e limites da T18](docs/editor.md#t18--áudio).

Na **T17**, abra o [projeto de margens e água](assets/water-demo/Projeto.engine.json) pelo [Editor.exe](Editor.exe) e use **F5**. Na aba **Ambiente → Água e margem**, ajuste nível, limites, cores, ondas e locomoção. Caminhe pela praia até começar a nadar; WASD move, Shift acelera e Espaço mantido eleva a flutuação. Em **Ambiente natural**, acrescente árvores/rochas como modelos editáveis do projeto. [Guia da T17 e limites](docs/editor.md#t17--água-configurável-e-integração-do-ambiente).

Na **T16**, abra o [projeto de terreno](assets/terrain-demo/Projeto.engine.json) pelo [Editor.exe](Editor.exe). Na aba **Ambiente → Terreno editável**, ative **Editar com pincel**, escolha Elevar/Abaixar/Suavizar/Pintar e arraste o botão esquerdo na superfície. Raio e intensidade são ajustáveis; Esc cancela o gesto e Ctrl+Z desfaz. Meio/Shift+meio/scroll continuam com a navegação Blender. Use **F5** para testar a física e **Salvar/Exportar jogo** para preservar o resultado. [Guia, criação e limites](docs/editor.md#t16--terreno-editável).

Na **T15**, abra o [laboratório de física](assets/physics-lab/Projeto.engine.json) pelo [Editor.exe](Editor.exe), pressione **F5** para testar e **F3** para ver corpos/eventos de gatilho. Para configurar: **Componentes → Adicionar componente → Corpo físico**, usando caixa sólida; ajuste massa, gravidade, atrito/quique e velocidade inicial. Em **Gatilhos e camadas**, crie uma área sem resposta sólida ou escolha as camadas com que um objeto interage. Parar/reiniciar restaura a autoria; a exportação conserva as configurações. [Guia da T15 e limites](docs/editor.md#t15--corpos-físicos-gatilhos-e-camadas-de-colisão).

Na **T14**, abra o [projeto de demonstração](assets/physics-demo/Projeto.engine.json) pelo [Editor.exe](Editor.exe) e use **F5**. Para configurar um objeto, acesse **Propriedades → Componentes → Colisão estática → Forma da colisão**: caixa legada, caixa orientada ou malha estática. Visualizar colisões mostra o volume/triângulos efetivos; o comando Apoiar acompanha as superfícies novas. Degraus de 50 cm, rampas, tetos, salto de 1,25 m, câmera e apoio dos pés foram conferidos. [Guia da T14 e limites](docs/editor.md#t14--colisão-com-formas-e-superfícies-reais).

Na **T13**, abra [Editor.exe](Editor.exe), crie/abra um projeto e selecione **Jogador → Personagem e animações**. **Criar recurso do manequim** disponibiliza o personagem atual como GLB editável, sem precisar dos FBX originais. Use **Importar personagem GLB** para outro humanoide pelo fluxo suportado. Configure os seis estados, ritmo, transição, altura/orientação e apoio dos pés; a prévia tem pausa, barra de tempo, enquadramento e escolha livre de clips sem alterar a cena. O recurso acompanha salvar/reabrir, recuperação e exportação. O [complemento Blender 0.2.0](tools/FirstEngine-Blender.zip) inclui exportação de personagem separada da cena estática. [Guia da T13, formato suportado e limites](docs/editor.md#t13--personagens-e-animações-como-recursos).

Na **T12**, abra [Editor.exe](Editor.exe) e use **Propriedades → Ambiente → Iluminação e sombras → Ativar iluminação editável**. Configure sol, ambiente e qualidade das sombras. Para acrescentar uma fonte local, selecione um objeto/grupo e escolha **Componentes → Adicionar componente → Luz pontual**; ajuste cor, intensidade e alcance e mova o objeto. Configurações acompanham salvar/reabrir, recuperação e exportação; luzes pontuais também acompanham prefabs. Cenas antigas mantêm a aparência anterior até ativar os controles. Sombras são projetadas pelo sol; luzes pontuais ainda não têm sombras próprias. [Guia da T12 e limites](docs/editor.md#t12--iluminação-e-sombras-no-editor-e-no-jogo).

Na **T11**, abra [Editor.exe](Editor.exe), selecione um objeto com Modelo e role **Propriedades → Materiais**. Escolha a parte, use **Criar e atribuir material** e ajuste a superfície. A edição afeta só o objeto por padrão; marque **Editar recurso compartilhado** para alterar o recurso usado por outras instâncias. **Importar textura PNG** cria uma cópia no projeto. Materiais acompanham salvar/reabrir, histórico, recuperação, prefabs e exportação. Rugosidade/metalicidade têm efeito aproximado na iluminação direcional; a T30 acrescentou mapas normal e ORM aos materiais editáveis. [Como usar, formatos e limites](docs/editor.md#t11--materiais-e-texturas-editáveis).

A consolidação **0.31.0** protege a renomeação de cenas acima do limite e preserva pequenas rotações locais de prefabs. No inspetor, **Hierarquia**, **Prefab** e **Componentes** podem ser recolhidos; a seção Prefab mostra ajustes/adições/exclusões e oferece **Conferir origem** para detectar arquivo ausente ou revisão diferente. Atualizar sem mudanças não cria histórico. [Como usar e limites](docs/editor.md#consolidação-da-etapa-b--versão-0310).

Na **T10**, selecione objetos e use **Propriedades → Prefab → Salvar seleção como prefab**. O recurso aparece em **Assets/Prefabs** na biblioteca; **Instanciar prefab** ou duplo clique cria um conjunto com IDs próprios e base apoiada em Y=0. Posicione a raiz identificada por **[Prefab]**. **Atualizar instância** preserva ajustes locais; **Restaurar origem** repõe os dados do recurso, mantendo o posicionamento da raiz; **Publicar na origem** grava suas mudanças no prefab. As outras instâncias só mudam ao serem atualizadas explicitamente. [Guia da T10](docs/editor.md#t10--modelos-reutilizáveis-de-objetos-prefabs).

Na **T09**, selecione um objeto e role **Propriedades** até **Componentes**. Use **Adicionar componente** para acrescentar Modelo ou Colisão por caixa; cada parte tem ativação independente e botão de remoção. Desmarque **Ajustar ao modelo** para editar centro e dimensões da caixa ou usar colisão sem malha. **Visualizar colisões** mostra os volumes na edição. Transformação permanece obrigatória. [Guia da T09](docs/editor.md#t09--objetos-com-componentes-configuráveis).

Cenas v1–v17 continuam abrindo; salvar grava v17 com mapas normal/ORM, v16 com interface configurada, v15 com coletáveis, v14 com transições, v13 com comportamentos, v12 com áudio/superfícies sonoras, v11 com água, v10 com terreno, v9 com corpos/gatilhos/filtros e v8 quando há formas de colisão novas e v7 quando há configuração de personagem, v6 quando há luzes/configurações de iluminação, v5 quando há apenas materiais, ou preserva v3/v4 sem esses dados, conforme os vínculos de prefab. Modelos desativados deixam de aparecer também no jogo, enquanto ocultação da T07 afeta só o editor. Componentes e suas propriedades seguem no histórico, recuperação, reimportação e exportação. A ilha original conserva seu fluxo de física anterior; corpos dinâmicos, gatilhos e filtros da T15 estão nas cenas editáveis/exportadas.

Use **+ Grupo** para criar um nó vazio ou selecione objetos e clique em **Propriedades → Hierarquia → Agrupar seleção**. Transformar o pai move seus filhos. **Aplicar pai** aceita manter a transformação mundial; **Desagrupar** preserva os filhos, enquanto **Excluir** remove a subárvore. Há coordenadas locais/mundiais, proteção de ciclos e integração com salvar, recuperar e exportar. [Guia da T08](docs/editor.md#t08--hierarquia-e-parentesco).

A **T07** permite selecionar vários objetos por **Ctrl+clique** na lista/visão e **Shift+clique** para intervalos na lista. Use **M/R/E** para transformar o conjunto pelo centro; a escala coletiva é uniforme. **Ctrl+D** duplica, **Delete** exclui e **Ctrl+Z** desfaz a operação inteira. **Ocultar/H**, **Mostrar**, **Bloquear** e **Desbloquear** ficam no painel Cena; **Alt+H** mostra todos. Esses estados são salvos, mas o teste e a exportação mantêm os objetos presentes no jogo. [Guia da T07](docs/editor.md#t07--seleção-múltipla-e-controle-dos-objetos).

Abra [Editor.exe](Editor.exe) para escolher **Novo projeto**, **Abrir projeto**, um projeto recente ou **Abrir demonstração**. Durante a edição, **Projeto → Início / Projetos recentes** retorna à abertura; **Voltar à edição** preserva a cena e as alterações pendentes. Cada projeto abre sua cena inicial salva. [Guia da abertura](docs/editor.md#t05--abertura-e-projetos-recentes). Selecione objetos pela lista ou pela visão 3D; altere posição, rotação, escala, modelo, colisão, céu, luz e início do jogador pelo inspetor. **F5/Testar** inicia a simulação e **Esc** volta à edição. Use **Projeto → Novo projeto** para criar uma pasta própria. Há **Salvar/Salvar como**, lista de cenas, criação de chão/blocos, desfazer/refazer, duplicação e reimportação com ajustes locais preservados. **Exportar jogo** gera uma pasta com executável e dados da cena inicial. [Guia completo](docs/editor.md).

No painel **Projeto | Recursos**, use **Importar GLB** para copiar um modelo estático para a biblioteca; depois, selecione-o e clique em **Adicionar a cena**. Importar não altera a cena. Cada inserção cria outro objeto e aceita desfazer/refazer; o arquivo e seu identificador são reutilizados. Salve a cena para persistir as instâncias. Ao reabrir o projeto, o modelo continua disponível sem depender do arquivo de origem. [Passo a passo e limites da importação](docs/editor.md#t02--importação-e-identificação-de-recursos).

Para posicionar diretamente, segure o botão esquerdo sobre um GLB em **Projeto | Recursos** e arraste para a visão 3D. A prévia verde indica o ponto de inserção; solte para confirmar ou use **Esc** para cancelar. Cada inserção gera uma ação de desfazer e reutiliza o recurso. [Guia do arraste e apoio](docs/editor.md#t03--arrastar-recursos-para-a-cena).

Arraste as divisórias para ajustar Cena, Propriedades, visão 3D e a área inferior; o layout é salvo ao soltar o mouse. **Interface → Restaurar layout padrão** recupera a organização inicial. Na área inferior, **Recursos** e **Mensagens** alternam a biblioteca e o histórico de diagnóstico; erros de operações abrem Mensagens automaticamente. Campos de texto, diálogos e painel em foco delimitam os atalhos. [Guia da interface](docs/editor.md#t04--organização-da-interface-e-diagnóstico).

Com alterações pendentes, uma **cópia de recuperação a cada 30 segundos** preserva os dados da cena e as configurações do projeto. Ao reabrir, escolha **Restaurar cópia**, **Ignorar cópia** ou **Agora não**. Restaurar deixa a edição pendente: confira e use **Salvar**; os originais são preservados até essa gravação explícita. Cenas ainda não salvas também são recuperáveis. Use **Interface → Criar cópia de recuperação agora** para experimentar e **Projeto → Recuperar edições** para consultar depois. Modelos/texturas continuam nos recursos originais e precisam estar disponíveis. [Guia da recuperação](docs/editor.md#t06--salvamento-automático-e-recuperação).

O salvamento recusa catálogos, configurações, fontes e modelos como destino. Se outra janela ou programa alterou a cena/projeto, a gravação é bloqueada e a edição permanece pendente. **Salvar como** em um novo arquivo preserva uma segunda versão; havendo conflito nas configurações do projeto, cria uma cópia independente da cena e mantém as configurações pendentes/recuperação para conferência. Falhar ou cancelar uma troca preserva também os metadados da edição atual. [Regras de salvamento e conflitos](docs/editor.md#salvamento-seguro-e-conflitos).

O [complemento Blender](tools/FirstEngine-Blender.zip) exporta objetos estáticos e caixas de colisão. O arquivo-fonte da demonstração é [clareira.blend](assets/editor-demo/clareira.blend). O editor precisa dos recursos da pasta do projeto; o executável do jogo da ilha continua independente. A ilha procedural ainda não foi migrada para o editor. Use os manipuladores na visão 3D ou os campos numéricos para ajustes precisos. Pincéis de terreno, materiais PBR completos e compilação C++ pela interface ficam para próximas etapas. A exportação já utiliza um runtime compilado; alterar apenas a cena não exige recompilar.

## Executar no Windows

**Para jogar sem terminal, dê dois cliques em [Jogar.exe](Jogar.exe), na raiz do projeto.** Ele abre somente a janela do jogo e pode ser executado fora da pasta do código. Não precisa das ferramentas de compilação para rodar.

Para preparar outra máquina ou recompilar depois de alterar o código, abra o terminal PowerShell na pasta do projeto:

```powershell
# Só na primeira vez: prepara as ferramentas portáteis.
.\scripts\setup.ps1

# Compila e abre o jogo.
.\scripts\build.ps1 -Action Run
```

As ferramentas já foram preparadas nesta máquina. Cada execução do script de compilação atualiza [Jogar.exe](Jogar.exe), [Editor.exe](Editor.exe) e o runtime de exportação em [tools/runtime](tools/runtime/). Feche o jogo e o editor antes de recompilar: se o Windows bloquear a substituição, o script informa o problema e não cria uma segunda versão. O nome alternativo usado anteriormente é removido após uma compilação bem-sucedida.

O setup baixa versões fixas de CMake, LLVM-MinGW e Ninja, verifica seus hashes SHA-256 e extrai tudo em `.tools/`. Não exige instalação global nem altera o PATH do Windows. Os downloads das ferramentas somam aproximadamente 237 MiB; a extração ocupa espaço adicional. Na primeira configuração, o CMake também baixa a raylib 6.2 de sua origem oficial, com hash verificado. É necessário acesso à internet nessa preparação.

O jogo começa com o mouse livre e o menu aberto. Use **seta para cima/baixo** para mover o seletor e **Enter** para ativar a opção destacada; clicar numa opção também a ativa. **Novo jogo** vem selecionado quando não há save; **Continuar**, quando há uma viagem salva. Durante a exploração, **Esc abre o menu e outro Esc o fecha**. No menu inicial, Esc retoma o save disponível; sem partida ativa ou salva, escolha Novo jogo. Ao perder o foco, o jogo também pausa. As ações usam a fila de teclas para reconhecer inclusive toques curtos entre frames.

| Controle | Ação |
|---|---|
| Mouse | Olhar ao redor |
| WASD | Caminhar; corrigir a direção durante o salto |
| Shift | Correr em pé em terra; acelerar a natação |
| Ctrl esquerdo (segurar) | Agachar; solte para levantar quando houver espaço acima da cabeça |
| Espaço | Toque curto para salto menor; mantenha pressionado durante a subida para atingir aproximadamente 1,50 m. Segurar na natação aumenta a flutuação |
| C | Alternar entre primeira e terceira pessoa durante a exploração; no menu, use a opção Câmera |
| Scroll do mouse | Aproximar/afastar a câmera em terceira pessoa, de 1,5 a 8 metros |
| E | Coletar o item sob a mira, a até 3 metros, sem parede no caminho |
| Tab | Abrir ou fechar o inventário de 16 slots; pausa a exploração e libera o mouse |
| Clique no inventário | Selecionar um item; clicar no destino move ou troca os itens |
| Esc | Fechar o inventário aberto; fora dele, alternar entre pausa e exploração |
| Setas para cima/baixo | Selecionar opções do menu; a lista dá a volta e pula opções indisponíveis |
| Enter | Ativar a opção selecionada no menu |
| Del na lista Carregar | Pedir a exclusão do salvamento selecionado; confirme na janela que aparece |
| Fechar a janela | Salvar a partida atual e encerrar |

O menu apresenta **Novo jogo**, **Continuar**, **Carregar jogo**, **Salvar jogo**, **Câmera** e **Sair do jogo** em uma única lista. As opções indisponíveis ficam desativadas. O mouse pode realçar uma linha, mas só o clique altera a seleção: ele não atrapalha a navegação pelas setas. Novo jogo preserva a preferência de câmera e a distância de zoom.

### Salvar e continuar

- **Novo jogo:** salva a partida em andamento, cria uma sessão independente e grava seu início em outro slot. As partidas anteriores permanecem disponíveis.
- **Continuar:** durante uma sessão, apenas sai da pausa; ao abrir o programa, retoma o salvamento válido mais recente.
- **Carregar jogo:** abre uma lista com nome automático da partida, data da gravação e tempo jogado. Use setas ou scroll e Enter, ou clique em uma linha. A lista rola quando há mais de cinco saves. **Esc** ou **Voltar** retorna ao menu.
- **Excluir salvamento:** em Carregar, clique em **Excluir** na linha ou selecione uma partida e pressione **Del**. A confirmação identifica a partida e começa em **Cancelar**; use setas e Enter ou o mouse. **Esc** cancela e mantém a lista aberta. A exclusão é permanente e afeta apenas o arquivo escolhido, inclusive saves antigos ou corrompidos. Se excluir a partida em andamento, a confirmação avisa que ela será encerrada sem salvar novamente; o salvamento automático não a recria ao fechar o jogo. Ao excluir a última entrada, a lista mostra que não há partidas e permite voltar. Falhas de acesso exibem um erro sem encerrar a sessão. Saves inválidos continuam acessíveis na lista para exclusão, mesmo quando nenhum pode ser carregado.
- **Salvar jogo:** atualiza somente o slot da partida aberta e mantém o menu visível, com confirmação. Não cria outra partida a cada gravação.
- **Sair do jogo ou fechar a janela:** salva automaticamente a partida ativa antes de encerrar, sem substituir os slots das outras sessões.

Os novos saves ficam no Windows em `%LOCALAPPDATA%/ValeDoExplorador/savegame-saves/`, separados por partida. O caminho independe da pasta de onde o executável foi aberto. O arquivo único das versões anteriores, `%LOCALAPPDATA%/ValeDoExplorador/savegame.v1`, aparece como **Partida anterior**; iniciar outra sessão não o substitui nem o move.

Cada save preserva posição, velocidade vertical, estado na água, agachamento, orientação do personagem, câmera, tempo de exploração, itens coletados e posição de cada item nos 16 slots. Carregar um slot restaura seu ponto gravado, inclusive durante um salto ou na água. Ao trocar para outra partida, a sessão que está sendo deixada é salva primeiro. Selecionar o slot da própria sessão restaura sua última gravação; **Continuar** mantém o estado atual em memória.

Cada coletável tem um identificador estável, independente do nome e da ordem na cena. O carregamento valida todo o arquivo antes de aplicar o estado; itens não são duplicados. Saves incompletos, incompatíveis ou inválidos exibem um erro e não alteram a sessão. Uma entrada corrompida não impede carregar as demais. A gravação usa um temporário e substitui apenas o arquivo da partida ativa ao concluir. Uma falha de escrita preserva a gravação anterior e impede trocar de partida antes de salvar a sessão atual. Se não for possível salvar ao sair, o jogo permanece no menu e oferece **Sair sem salvar**.

O formato interno agora é v4: além da velocidade horizontal, grava o limite de controle no ar e se a subida já foi encurtada ao soltar Espaço. Isso preserva o salto curto, o impulso de corrida e as próximas correções de direção ao carregar. Saves v1, v2 e v3 continuam legíveis: v1 usa postura em pé; v1/v2 iniciam com velocidade horizontal zero. Nos formatos antigos, o limite no ar é inferido da velocidade salva e o salto começa sem corte de subida. Comandos de teclado pendentes são descartados ao carregar. As prévias gráficas não leem nem gravam saves pessoais. Para testes isolados, `--save-path caminho/arquivo.v1` usa esse arquivo como save antigo e mantém os novos slots em `caminho/arquivo-saves/`. Não há salvamento em nuvem nem migração genérica de formatos futuros.

O cenário contém módulos, madeira, minérios, plantas e cristais para testar interação e inventário. Coletar um item o retira da cena e ocupa o primeiro slot livre. Não há objetivo definido nem mensagem de vitória ao recolher todos os objetos.

O núcleo de exploração mede aproximadamente **48 × 44 metros**, com acampamento, colinas de encostas contínuas, uma ravina rasa atravessada por ponte e ruínas com um arco curvo e escadaria. Agora ele fica em uma **ilha**, cercada por praias e mar: o terreno desce gradualmente até o fundo, sem os quatro bloqueios invisíveis anteriores. A malha de terra e fundo mede **96 × 88 metros**; é possível continuar nadando além dela. Árvores de copas arredondadas e pedras suavizadas substituem as formas facetadas anteriores. À direita do início, há plataformas de **25 cm, 50 cm, 1 m e 1,25 m**: as duas primeiras dispensam pulo; as outras permitem testar os saltos. Um cristal fica sobre a plataforma de 1 m.

Em terceira pessoa, o personagem usa o manequim azul neutro do **Mixamo**, importado do arquivo fornecido pelo usuário. A malha possui **31.604 vértices e 55.320 triângulos**, com duas superfícies e materiais de cor sólida; o FBX não contém imagens de textura. A escala foi normalizada para **1,80 m**, com eixo vertical e orientação frontal compatíveis com o jogo. O clipe **Neutral Idle**, de 264 quadros a 30 FPS (aproximadamente 8,77 s), anima o repouso com transição gradual para o movimento. Os 65 ossos da origem são adaptados às 20 articulações do jogo; os dedos ficam em uma pose relaxada e acompanham o punho. Na revisão 0.16.0, os outros seis clipes fornecidos passam a animar caminhada, corrida, pulo, repouso agachado e as duas transições de postura. Os ajustes de terreno e as passadas agachadas/natação continuam usando apoio procedural. A integração mantém o controlador físico e os saves existentes. [Origem, conversão e licença](assets/character/README.md) estão documentadas.

[MixamoAnimator.cpp](src/game/MixamoAnimator.cpp) combina os clipes e reconstrói a pose com comprimentos fixos. Caminhada e corrida compartilham uma fase alinhada no contato do pé direito; a distância realmente percorrida controla o ritmo. As translações X/Z dos arquivos são removidas durante a conversão. No pulo, a animação usa as fases de decolagem, ápice, descida e recuperação, acompanhando a velocidade vertical física. A preparação inicial do clipe não atrasa o comando de pular, e seu deslocamento vertical não soma outro salto ao controlador.

Cada pé consulta a altura e a normal do terreno ou o topo dos sólidos. O apoio fica fixo durante o contato, é liberado em curvas antes de acumular torção e se acomoda ao repouso quando o personagem para. A cinemática inversa mantém os comprimentos da coxa (**40,49 cm**) e da canela (**41,99 cm**); quando o alvo ultrapassa o alcance, o quadril se ajusta e o tornozelo é limitado sem esticar a malha. As rotações capturadas animam quadril, coluna, cabeça, braços e pés, incluindo os dedos dos pés. Os dedos das mãos continuam na pose relaxada usada na conversão do modelo.

As transições de agachamento acompanham a altura permitida pelo controlador, podendo ser interrompidas ou invertidas ao soltar/pressionar Ctrl. Um teto baixo continua impedindo levantar. O repouso agachado usa o clipe fornecido; a caminhada agachada combina esse tronco com passadas procedurais. A natação conserva a animação procedural, com mistura gradual ao entrar ou sair da água. Os segmentos do corpo conservam seus comprimentos durante essas misturas.

O jogo mantém as proporções originais do manequim Mixamo, com braços de **27,33 cm** e antebraços de **27,54 cm**. Os comprimentos, pivôs de repouso e deslocamentos de quadril, ombros e coluna são extraídos da mesma referência usada pela malha. A sombra usa a mesma pose da imagem principal.

### Agachar

Segure **Ctrl esquerdo** para agachar. A colisão passa de **1,80 m para 1,30 m**, a câmera desce gradualmente até **1,12 m** e a velocidade fica em **1 m/s**. Shift não acelera essa postura e o pulo fica bloqueado enquanto agachado. A pose abaixa quadril e tronco, flexiona os joelhos e usa passadas mais curtas, mantendo o apoio dos pés.

Ao soltar a tecla, o personagem só levanta se a caixa em pé couber no local. Se houver teto baixo, permanece agachado e levanta automaticamente ao sair. Na entrada de uma passagem, a altura disponível também limita a transição visual para evitar que a cabeça ou a câmera atravessem o teto. Ctrl não funciona como mergulho durante a natação. O salvamento preserva o agachamento, inclusive sob obstáculos.

### Terra e água

- **Solo seco:** caminhada, corrida, salto e degraus mantêm o comportamento anterior.
- **Água rasa:** os pés continuam apoiados no fundo; a velocidade diminui conforme aumenta a imersão.
- **Água profunda:** a natação começa automaticamente quando a água passa de aproximadamente 1,20 m acima dos pés e há profundidade suficiente. A flutuação amortecida estabiliza o personagem com a cabeça fora da água. WASD nada, Shift acelera e segurar Espaço eleva um pouco o corpo, sem sair voando.
- **Volta à praia:** ao recuperar apoio no fundo, o personagem passa por água rasa e volta à caminhada. Uma margem entre os limiares evita alternar rapidamente de estado na costa. Em cima da ponte, continua andando normalmente.

A superfície usa cores de profundidade, transparência, ondulação visual, brilho e uma faixa de espuma na costa. Pequenos círculos marcam o contato do personagem; se a câmera ficar submersa, recebe uma tonalidade azul. O nível físico é constante em **Y = -0,60 m**: as ondulações não alteram as colisões. Ainda não há mergulho livre, oxigênio, afogamento, correnteza, objetos flutuantes ou simulação de fluidos. A natação fora da ilha não reinicia nem teletransporta o jogador; use Novo jogo no menu se quiser retornar rapidamente (reinicia também a coleta).

A câmera fica sobre o ombro e se aproxima quando encontra uma parede ou o piso; o zoom escolhido volta a valer quando o caminho fica livre. Muito perto do personagem, o modelo é ocultado para não aparecer o interior dele. O alcance de coleta continua sendo de 3 metros a partir do personagem, e uma parede entre ele e o item bloqueia a coleta mesmo que a câmera consiga ver o objeto.

### Iluminação e materiais

A luz solar tem direção fixa, cor quente e preenchimento ambiente levemente azulado nas áreas sombreadas. Árvores, pedras, construções, recursos e personagem projetam sombras no terreno e nos objetos; a água também recebe essas sombras. O corpo continua projetando sombra em primeira pessoa, mesmo quando seu desenho fica oculto para a câmera. O brilho da água e a posição do sol no céu seguem a mesma direção de luz.

O mapa de sombras tem **2048 × 2048 pixels**, com projeção fixa de **76 × 76 metros** cobrindo a ilha. O filtro suaviza as bordas e corrige a comparação conforme a inclinação da superfície, reduzindo faixas no chão. O preenchimento ambiente mantém as áreas sombreadas legíveis. Fora dessa projeção, a sombra desaparece gradualmente; ainda não há cascatas para mundos grandes, ciclo de dia/noite ou iluminação global.

Árvores, pedras, arco e detalhes da ponte formam uma malha estática, enviada uma vez à GPU e reutilizada nos dois passes. Isso evita reconstruir todos esses vértices a cada quadro. As normais das formas alongadas usam a escala inversa para manter a iluminação correta.

Grama, terra dos caminhos, areia e rocha usam **materiais procedurais calculados por pixel**, sem imagens externas. Variações maiores quebram a uniformidade, detalhes menores sugerem granulação e pequenas irregularidades alteram a iluminação. Altura, inclinação e ruído misturam os materiais suavemente; a areia junto à água fica mais escura e recebe brilho discreto. Os detalhes menores diminuem à distância para reduzir cintilação. Esse relevo fino é apenas visual: física, alturas do terreno e saves continuam com a mesma representação. Os materiais acompanham uma futura alteração das alturas sem precisar pintar uma textura separada.

### Interface

A interface usa tons de floresta e areia, títulos discretos e textos suavizados. Durante a exploração, ficam visíveis o título discreto, a bússola e os atalhos, sem objetivo ou contadores de coleta. A capacidade ocupada aparece dentro do inventário. O nome do item e a ação de coletar aparecem quando há um objeto ao alcance. O menu reúne início, continuação, salvamento, carregamento, câmera e saída, com um seletor destacado. Contadores de FPS, coordenadas e informações técnicas foram retirados da tela de exploração.

No Windows, a interface usa as fontes Segoe UI e Georgia já presentes no sistema, sem copiá-las ou distribuí-las com o jogo. Se os arquivos não existirem, usa a fonte padrão da raylib.

### Inventário de slots

**Tab** abre uma grade **4 × 4**. Cada unidade ocupa um slot, com ícone e quantidade. Passe o mouse sobre um item para ver nome e tipo. Clique nele e depois em outro slot para mover; se o destino estiver ocupado, os dois itens trocam de lugar. Tab ou Esc fecha o inventário sem perder itens, mesmo se uma movimentação ainda não tiver sido concluída.

A capacidade inicial é de 16 slots. A coleta verifica o espaço antes de remover o objeto do cenário: se o inventário estiver cheio, o item fica no mundo. O modelo de dados recebe a capacidade pelo construtor, preparando a organização para futuras bolsas e mochilas; crafting, equipamentos, empilhamento e aumento da capacidade durante o jogo ainda não foram implementados.

No VS Code, use **Terminal → Executar Tarefa → Executar jogo**. **Ctrl+Shift+B** compila. As tarefas estão em [.vscode/tasks.json](.vscode/tasks.json).

## O que é engine e o que é jogo

```text
src/
  engine/
    Application       Janela, ciclo de atualização e desenho
    CharacterController  Movimento, gravidade e colisões do personagem
    PlayerCamera      Modos de câmera, rotação, zoom e proteção contra paredes
    Scene             Objetos sólidos, itens e consultas por raio
    HeightField       Amostras de altura, superfície, normais e colisão por raios
    TerrainMesh       Malha do terreno e atualização da GPU após mudanças nas alturas
    WorldLighting     Luz solar, mapa de sombras e materiais procedurais do terreno
    StaticGeometry    Construção e cache da geometria estática na GPU
    WaterSurface      Nível, velocidades e estados da interação com água
    WaterRenderer     Superfície, profundidade visual, espuma e círculos de contato
  game/
    SandboxGame       Controles, regras, passes de desenho e interface principal
    SandboxLevel      Relevo, colocação dos recursos e elementos do cenário
    Inventory         Capacidade, slots, coleta e troca de itens
    InventoryView     Grade 4×4, ícones, seleção e detalhes
    ExplorerAnimator  Passadas, apoio dos pés, joelhos e transições de postura
    ExplorerModel     Malha Mixamo, materiais, deformação e envio à GPU
    NeutralIdle       Leitura do repouso e pose procedural de apoio
    MixamoAnimator    Biblioteca de clipes, transições e ajuste dos pés ao terreno
    ExplorerRig       Dimensões anatômicas geradas a partir da malha
    UiTheme           Tipografia, cores e componentes compartilhados da interface
    GameMenu          Seletores, lista de saves com rolagem e disponibilidade das opcoes
    SaveGame          Formato versionado, validacao e biblioteca de partidas independentes
  main.cpp            Inicialização e argumentos de execução
tests/
  EngineTests.cpp     Verificações sem abrir janela
```

A engine fornece mecânicas sem definir objetivos para a exploração. O jogo monta uma cena, traduz as teclas em comandos e usa os serviços da engine para mover o jogador e encontrar objetos.

O inventário usa slots opcionais em memória; o save persiste os identificadores de seus itens e a posição dos slots. Novo jogo limpa a sessão, e Carregar a restaura. Os coletáveis usam um tipo simples compartilhado com a cena; uma abstração mais genérica de interação pode surgir quando um segundo jogo exigir isso.

## Por onde estudar

1. [main.cpp](src/main.cpp): cria a aplicação e o jogo. A ordem garante que a janela exista antes de usar os recursos gráficos.
2. [Application.cpp](src/engine/Application.cpp): veja o ciclo **atualizar → desenhar**. `deltaTime` representa os segundos decorridos desde o último frame.
3. [SandboxLevel.cpp](src/game/SandboxLevel.cpp): comece por `build()`, que gera o relevo e posiciona paredes, plataformas e itens. Depois leia `update()` em [SandboxGame.cpp](src/game/SandboxGame.cpp), que interpreta mouse e teclado.
4. [CharacterController.cpp](src/engine/CharacterController.cpp): a posição fica nos pés do jogador. A câmera usa essa posição mais a altura dos olhos. A gravidade altera a velocidade vertical, e o pulo fornece um impulso para cima.
5. [Scene.cpp](src/engine/Scene.cpp): um raio sai da câmera na direção da mira. O item só pode ser coletado se estiver próximo e se nenhum sólido bloquear o raio.
6. [PlayerCamera.cpp](src/engine/PlayerCamera.cpp): primeira pessoa usa os olhos como posição; terceira pessoa desloca a câmera para trás e para o lado. Um teste com as caixas expandidas reserva espaço para a câmera e evita atravessar paredes.
7. [Inventory.cpp](src/game/Inventory.cpp): separa a capacidade e a transferência de itens da interface de slots em [InventoryView.cpp](src/game/InventoryView.cpp).
8. [ExplorerAnimator.cpp](src/game/ExplorerAnimator.cpp): calcula apoios, trajetórias dos pés e joelhos sem usar GPU. [ExplorerModel.cpp](src/game/ExplorerModel.cpp) deforma os vértices conforme os pesos de 20 articulações, atualiza posições e normais na GPU e usa os materiais incorporados. [MixamoAnimator.cpp](src/game/MixamoAnimator.cpp) reproduz os clipes Mixamo, combina as posturas e ajusta os pés ao terreno; [ExplorerRig.hpp](src/game/ExplorerRig.hpp) mantém as dimensões da malha e do animador em acordo.
9. [HeightField.cpp](src/engine/HeightField.cpp): a altura é interpolada nos mesmos triângulos usados para desenhar. O percurso DDA visita apenas as células cruzadas por cada raio.
10. [TerrainMesh.cpp](src/engine/TerrainMesh.cpp): transforma as alturas em uma malha com normais suaves. Os materiais são calculados por pixel em [WorldLighting.cpp](src/engine/WorldLighting.cpp). [UiTheme.cpp](src/game/UiTheme.cpp) centraliza fontes e aparência da interface.
11. [WaterSurface.hpp](src/engine/WaterSurface.hpp) define o nível e as velocidades usados pelo controlador. [WaterRenderer.cpp](src/engine/WaterRenderer.cpp) deriva a profundidade visual das mesmas alturas e atualiza seu mapa quando o terreno muda.

Coordenadas: **Y aponta para cima**; X e Z formam o plano do chão. Adotamos **1 unidade = 1 metro**. A câmera inicial olha aproximadamente para -Z.

### Experimentos pequenos

- Ajuste as velocidades usadas pelo jogo em [MovementTuning.hpp](src/game/MovementTuning.hpp). Altere `walkSpeed`, `sprintSpeed`, `jumpHeight`, `gravity` e `stepHeight` em [CharacterController.hpp](src/engine/CharacterController.hpp). Modifique uma variável por vez e observe o efeito. `stepHeight = 0.50f` define a subida automática de até 50 cm.
- `jumpHeight = 1.50f` expressa diretamente a altura desejada em metros. O impulso inicial é calculado por `sqrt(2 × gravidade × altura)`; a resistência do ar resulta em um ápice ligeiramente abaixo desse valor. O salto completo permite subir nas plataformas de 1 m e 1,25 m, inclusive junto à lateral com o comando de movimento mantido. Soltar Espaço cedo produz um salto menor. Uma futura habilidade poderá modificar essa configuração, sem precisar adivinhar uma velocidade de pulo.
- Mude a posição, a cor e o tipo de um recurso em [SandboxLevel.cpp](src/game/SandboxLevel.cpp).
- Adicione uma caixa sólida em `build()` e tente saltar sobre ela.
- Mude o alcance de interação na chamada a `findCollectible()`.

### Física do salto e da queda

O controle de jogo foi revisto a partir de três referências primárias: [AirControl do CharacterMovement da Unreal](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UCharacterMovementComponent?application_version=5.8), [Jump da Unreal, com duração do botão](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/ACharacter/Jump?lang=en-US), e [Building a Better Jump, Kyle Pittman / GDC 2016](https://www.gdcvault.com/play/1023559/Math-for-Game-Programmers-Building). [Celeste & Forgiveness, Maddy Thorson](https://www.mattmakesgames.com/articles/celeste_and_forgiveness/index.html) explica as tolerâncias de borda e de comando antecipado, já presentes. São referências de mecânicas; os valores abaixo foram escolhidos para este protótipo de exploração 3D, sem copiar o controlador ou adicionar dash, pulo duplo e escalada.

As referências usadas são as [equações de movimento balístico da NASA](https://www1.grc.nasa.gov/beginners-guide-to-aeronautics/ballistic-flight-equations/), a [equação de arrasto](https://www1.grc.nasa.gov/beginners-guide-to-aeronautics/drag-equation/), a explicação de [queda com resistência do ar](https://www1.grc.nasa.gov/beginners-guide-to-aeronautics/falling-object-with-air-resistance/) e o valor de [gravidade padrão do NIST](https://www.nist.gov/pml/special-publication-811/nist-guide-si-appendix-b-conversion-factors/nist-guide-si-appendix-b9).

- **Gravidade base:** `9.80665 m/s²`. A descida usa um multiplicador de **1,25**, e a subida após soltar Espaço usa **2,4**, para priorizar resposta ao comando.
- **Altura variável:** o salto completo mantém aproximadamente **1,50 m**, com velocidade inicial `sqrt(2gh)`, cerca de **5,42 m/s**. Soltar Espaço durante a subida aumenta a gravidade até o ápice, produzindo um salto menor sem cortar a velocidade abruptamente. Um toque muito curto atinge cerca de **60–80 cm**; segurar mais permite alturas intermediárias. Soltar durante a descida não acrescenta impulso, e apertar de novo no ar não reabre a sustentação. Os eventos de pressionar/soltar no mesmo quadro e os toques curtos no buffer são tratados. `jumpReleaseGravityMultiplier` configura esse efeito; 1 o desativa.
- **Decolagem:** Espaço com uma direção de WASD aplica o impulso nessa direção, mesmo parado, encostado em um obstáculo ou mudando a direção da caminhada. Shift escolhe o impulso de corrida. A decolagem preserva o embalo da corrida mesmo se Shift for solto junto de Espaço; com uma direção pressionada, aproveita a maior velocidade entre a aproximação real e o impulso escolhido. Sem direção pressionada, o salto conserva a velocidade de aproximação; parado e sem direção, o pulo é vertical. A diagonal é normalizada.
- **Tolerância do comando:** Espaço até **120 ms antes de aterrissar** fica pendente e dispara uma vez ao recuperar apoio. Ao sair andando de uma borda, há até **80 ms** para iniciar o salto. A tolerância é consumida na decolagem e não permite pulo duplo; comandos antigos expiram. Agachar, nadar, reiniciar e carregar descartam comandos pendentes. `jumpBufferTime` e `coyoteTime` configuram essas janelas; elas são assistências de jogabilidade e não alteram a gravidade, altura ou arrasto. A animação reconhece também a impulsão iniciada nessa curta saída de borda.
- **Controle no ar:** WASD corrige progressivamente a direção, com aceleração horizontal limitada a **12 m/s²**. Soltar WASD desacelera suavemente a **2 m/s²**, além do arrasto. Não há parada ou inversão instantânea. A velocidade desejada respeita o limite definido na decolagem ou ao deixar o solo: normalmente **1,8 m/s**, ou **5 m/s** com corrida. Alternar Shift no ar não aumenta esse limite, e diagonais são normalizadas. `airAcceleration` e `airBraking` configuram a resposta.
- **Continuidade na decolagem:** durante a subida, o deslocamento vertical é varrido antes do horizontal. Assim, a colisão já considera a elevação dos pés, evitando cancelar o avanço em encostas ou no quadro em que os pés liberam uma borda. Um bloqueio do terreno preserva a elevação já aplicada. A descida continua testando o apoio na posição horizontal nova; tetos e plataformas finas permanecem sólidos.
- **Contato com obstáculos:** a antiga recuperação instantânea de velocidade junto à borda foi substituída pelo mesmo controle progressivo usado no voo. Segurar a direção permite avançar quando os pés passam realmente do topo e há espaço, inclusive para ajustar a aterrissagem na descida. A parede continua bloqueando o corpo enquanto não houver altura; não há elevação automática no ar nem travessia de teto. Degraus de até 50 cm continuam automáticos apenas no chão.
- **Descida:** depois do ápice, `fallGravityMultiplier = 1.25` torna a queda um pouco mais rápida, preservando a altura máxima. Não existe suspensão adicional no ápice.
- **Resistência do ar:** aceleração `a = controle_horizontal + (0,-g_efetiva,0) - k·|v|·v`, com `k = g_base·fallGravityMultiplier/vt²`. Atua contra a velocidade completa. Isso mantém a velocidade terminal configurada em **55 m/s** mesmo com a descida ajustada. É um parâmetro simplificado, sem simular todas as posturas humanas; zero desativa o arrasto.
- **Integração:** método do ponto médio (RK2), com subpassos de no máximo **1/120 s**, integrando também a aceleração lateral. Com gravidade constante e sem arrasto/controle, recupera `v·dt + a·dt²/2`. A [documentação do Box2D](https://box2d.org/documentation/md_simulation.html) também discute o uso de subpassos para contatos mais estáveis; a engine permanece própria e não depende dessa biblioteca.
- **Impacto:** o contato lateral remove a componente bloqueada e preserva o movimento ao longo de uma parede. Um teto interrompe a subida, e a gravidade passa a puxar o corpo para baixo. Varreduras impedem atravessar plataformas finas em quedas rápidas. O amortecimento visual da aterrissagem acompanha a velocidade do impacto.

É um controlador cinemático voltado à jogabilidade, com gravidade e arrasto aproximados. Para experimentar o modo balístico anterior, use `airAcceleration = airBraking = 0` e `fallGravityMultiplier = jumpReleaseGravityMultiplier = 1`; com `terminalFallSpeed = 0`, a trajetória coincide com a parábola ideal. Não há simulação de massa distribuída, vento, ragdoll, dano de queda ou forças por músculo. O jogo configura 1,8 m/s de caminhada e 5 m/s de corrida em [MovementTuning.hpp](src/game/MovementTuning.hpp), evitando acelerar o clipe de caminhada em aproximadamente 2,5 vezes. As configurações genéricas da engine continuam independentes das velocidades escolhidas pelo jogo.

### Como funciona a colisão inicial

O jogador é uma caixa vertical; paredes e plataformas também são caixas alinhadas aos eixos (**AABB**). O controlador verifica cada eixo e limita o movimento até a face do obstáculo mais próximo. Isso permite deslizar ao longo de paredes e evita atravessar caixas finas. Pequenos subpassos estabilizam a gravidade. A direção diagonal é normalizada para não correr mais rápido ao pressionar duas teclas.

Ao encontrar um bloqueio horizontal enquanto está no chão, o controlador tenta subir até 50 cm, avançar e apoiar os pés. A tentativa só é aceita se melhorar o avanço, encontrar apoio e houver espaço para o corpo inteiro. Se um teto impedir a passagem, a colisão normal é preservada. O personagem não usa essa subida automática enquanto está no ar.

O terreno contínuo é consultado separadamente dos sólidos. O controlador acompanha subidas suaves, mantém contato em descidas e verifica o espaço acima da cabeça. Encostas acima de `maxSlopeDegrees` (48 graus por padrão) bloqueiam a caminhada. Câmera e interação também consultam o terreno: a câmera não atravessa a encosta e uma colina bloqueia a seleção de itens atrás dela.

Os sólidos ainda usam caixas alinhadas aos eixos e esperam que o personagem comece fora deles. Não há resolução geral de sobreposições, caixas giradas ou corpos físicos móveis. Árvores e pedras têm colisores aproximados; as folhas são visuais. A iluminação usa luz direcional, preenchimento ambiente, névoa de distância e mapa de sombras para as superfícies visíveis.

### Terreno contínuo e preparação para edição

O relevo usa amostras espaçadas a cada **50 cm**, sem quantizar a altura. Funções contínuas formam colinas, ondulações e a ravina. A malha interpola normais para obter superfícies visualmente suaves; os materiais usam posição, altura e inclinação em cada pixel. Ela continua sendo composta por triângulos internamente, como na renderização 3D convencional; o aspecto de blocos e degraus do terreno foi removido.

[HeightField.hpp](src/engine/HeightField.hpp) armazena os dados sem depender da GPU. `setSample()` altera uma altura e incrementa uma revisão. A física e os raios passam a consultar os valores novos imediatamente; [TerrainMesh.cpp](src/engine/TerrainMesh.cpp) reconstrói a malha na próxima renderização. Isso prepara uma futura ferramenta de esculpir o terreno, mas esta versão ainda não oferece pincel, escavação nem salvamento das alterações.

Um heightfield representa uma altura por coordenada X/Z. Ele serve para elevar, abaixar e suavizar o chão; cavernas e saliências exigiriam outra representação. Uma futura edição também precisará tratar os objetos apoiados no terreno e a persistência dos dados.

## Compilar e verificar

```powershell
# Compilar sem abrir a janela.
.\scripts\build.ps1

# Verificações de movimento, colisão e interação, sem janela.
.\scripts\build.ps1 -Action Test

# Abre uma janela por 12 frames e encerra automaticamente.
.\scripts\build.ps1 -Action SmokeTest

# Criar uma versão otimizada.
.\scripts\build.ps1 -Configuration Release
```

As **824 verificações em 34 grupos** cobrem movimento, degraus, salto, câmera, inventário e coleta. Incluem pulo em 30, 60 e 144 FPS, aterrissagem nas plataformas de 1 m e 1,25 m com o salto base e em 1,75 m com configuração ampliada e a caminhada pela ponte até as ruínas. Os testes do terreno conferem interpolação, raios, edição das alturas, encostas, tetos e oclusão. Os novos testes verificam água rasa, queda no mar, estabilidade da flutuação, velocidades de natação em diferentes FPS, saída pela praia, colisões na água, ponte seca e ausência de bloqueio no litoral. As animações são verificadas quanto a apoio independente, orientação da sola, pé plantado, postura no ar, comprimento da perna e continuidade das passadas. As regressões de pernas incluem corrida em curva no plano e em encostas, descidas com inversão de direção em 30/60/144 FPS, limites de alcance, alvos singulares e transições entre queda, terra e natação. Um teste específico mantém caminhada/corrida por oito segundos em retas e curvas, verifica que as duas pernas continuam alternando e que os braços acompanham a perna oposta, também em 30/60/144 FPS. Os testes de menu conferem seleção, navegação circular e opções desativadas. Os testes de save verificam persistência entre objetos novos, IDs estáveis, slots vazios e trocados, retomada do salto/natação, arquivos corrompidos e falhas de escrita sem perda do save anterior. Os testes de agachamento conferem velocidade e câmera em 30/60/144 FPS, passagem sob teto, impedimento de levantar/pular sem espaço, degraus, encostas, comprimento dos ossos, retomada sob teto e migração de saves v1/v2. Os braços também são medidos durante caminhada, corrida, agachamento, salto e natação, incluindo as transições. Outra regressão confere contrarrotação do tronco e continuidade dos punhos ao acelerar, correr e parar. As regressões de virada cobrem mudanças de 90°/180°, paradas e obstáculos de 1 m, andando, correndo e agachado, no plano e em encostas, a 30/60/144 FPS. Conferem também a separação dos pés e o plano de rotação da malha das pernas. Três regressões adicionais medem a flexão do peito e a transferência vertical do peso na corrida, a mudança de postura entre subida e ápice do salto, a compressão e recuperação da aterrissagem e os comprimentos da coluna e do pescoço em diferentes posturas, a 30/60/144 FPS. Seis regressões adicionais conferem a persistência de partidas independentes, atualização somente do slot ativo, compatibilidade com o save único anterior, escolha e continuação do estado correto, falhas de escrita e corrupção sem perda dos demais saves, navegação e rolagem da lista e isolamento entre bibliotecas de teste. Sete regressões de física comparam a trajetória sem arrasto e o tempo de voo com as equações analíticas em 24/30/60/144/240 FPS; conferem conservação de impulso ao soltar ou inverter as teclas e sair de bordas, queda com arrasto contra a solução analítica até a velocidade terminal, contato tangencial com paredes, quedas rápidas em plataformas de 1 cm e persistência do arco completo ao salvar no ar. Quatro regressões do salto direcional conferem o impulso parado e ao mudar de direção, saltos encostados em obstáculos de 65 cm e 1 m nas quatro direções, caminhada/corrida, quinas diagonais sem ganho de velocidade e bloqueio do avanço em paredes altas e tetos, ausência de avanço sem comando após colisão e correção da aterrissagem na descida, em 30/60/144 FPS. Oito regressões adicionais conferem comando antecipado antes do contato e consumo único, expiração sem pulo no ar, tolerância curta na borda em 30/60/144/240 FPS, descarte de comandos ao agachar/reiniciar/carregar, exclusão persistente de um slot sem afetar os outros, exclusão de saves antigos/corrompidos, rejeição de caminhos inválidos e diretórios, confirmação com Cancelar como padrão e acesso à lista contendo apenas saves inválidos. Sete regressões do novo controle medem alturas progressivas por duração do botão em 30/60/144/240 FPS, direção e frenagem graduais, limites ao alternar Shift e diagonais, toque antecipado curto sem impulso repetido, descida mais rápida com altura e velocidade terminal preservadas, colisão lateral e anatomia durante o controle no ar e retomada exata do corte/limite de corrida no save v4. Os testes analíticos mantêm um modo com assistências desativadas; os saves antigos v1/v2/v3 são migrados e validados. Quatro regressões de decolagem conferem a preservação do embalo ao soltar Shift, ausência de quadros sem avanço em encostas de diferentes inclinações, liberação da borda antes da colisão horizontal e acesso ao bloco real de 1,25 m andando/correndo, em 30/60/144/240 FPS. Os testes de altura variável e obstáculos foram atualizados para a altura base de 1,50 m. Cinco verificações do Mixamo conferem a malha convertida, escala, pesos, repetição e interpolação dos clipes, retirada de root motion, limites das transições, comprimentos dos ossos reais em curvas/encostas, agachamento sob teto e pulo sem espera ou deslocamento duplicado. Trinta e sete verificações de transformação, navegação e posicionamento cobrem conversão de matrizes, componentes independentes, escala positiva, apoio por caixas, alinhamento à grade, histórico de gestos, cancelamento e interação com os manipuladores em frames de mouse, incluindo encaixe angular com escala não uniforme e eixos locais/mundiais. A navegação também é verificada quanto a órbita, pan proporcional a pixels, limites de zoom, enquadramento em diferentes proporções de tela, bloqueio por campos/diálogos, perda de foco e correspondência entre projeção ortográfica e manipuladores. Cento e vinte e um testes de integração exercitam os widgets do editor para criar/cancelar cenas, cancelar e repetir o primeiro salvamento, renomear a cena inicial e bloquear nomes ocupados; somente o seletor nativo de arquivos é simulado. Os fluxos da biblioteca incluem duplo clique em cena de subpasta, salvar/descartar/cancelar antes de trocar e verificação de modelos sem inserção na cena. Os fluxos de importação verificam cancelamento, importação sem alterar a cena, inserções com recurso compartilhado e desfazer/refazer, reabertura sem a origem externa, compatibilidade com o importador anterior e arquivos inválidos. Dez testes da biblioteca conferem SHA-256, persistência, reutilização por conteúdo, conflitos de nomes, validação, proteção do registro, falhas de escrita, restauração de arquivos ausentes, projeto movido/exportado e preservação dos objetos locais ao reimportar Blender. Os novos testes do arraste cobrem prévia sem alterar a cena, cancelamento por Esc/soltar fora/perda de foco, contato nos triângulos de modelos transformados, três inserções com recurso compartilhado, desfazer/refazer, persistência/exportação, perspectiva/ortográfica, plano virtual, céu sem apoio, GLB inválido, alteração do arquivo durante o gesto e extensão maiúscula. O teste de interface também desenha pelo backend gráfico real, permitindo capturas da prévia. Treze testes de interface conferem limites e persistência do layout, recuperação sem sobrescrever preferências corrompidas, falha de gravação preservando o arquivo anterior, restauração, mensagens com contexto/repetições, limite de histórico, filtros, UTF-8 e regras de atalhos. Nove novos fluxos gráficos exercitam divisórias reais, reabertura e restauração pelo menu, erro de importação no histórico, filtros/busca/limpeza, atalhos em campos e painéis, diálogo modal, janela menor e arraste após redimensionar. Oito testes de catálogo cobrem recursos independentes da cena, classificação de JSON, navegação, busca com acentos, filtros, informações, atualização e limites da varredura. Nove verificações de arquivos de cena cobrem nomes legíveis, renomeação da cena inicial e de cenas secundárias, preservação de recursos e fonte Blender, conflitos de nomes, falhas de escrita com restauração e exportação após renomear. Dez verificações de projetos cobrem criação, persistência, caminhos internos, primitivas, cópia portátil de cenas, exportação relocável, recursos usados, proteção de versões anteriores e falhas sem pacote incompleto. O teste gráfico compila os shaders, cria o mapa de sombras e confirma a inicialização e o desenho; não substitui experimentar os controles manualmente.

Onze testes de projetos recentes verificam ordem/deduplicação, caminhos equivalentes, UTF-8, datas, limite de 20 entradas, remoção sem apagar projetos, JSON inválido, falhas de gravação, limites e preferências desativadas. Doze novos fluxos gráficos conferem a abertura vazia, criação/abertura/cancelamentos, recentes após reiniciar, arquivo ausente, remoção, troca com alterações pendentes, projetos/recursos inválidos, falha nas preferências, retorno à edição, saída, busca e janela menor. Com a T13, somam 533 verificações em 24 grupos (387 sem GPU, incluindo quatro da ponte simulada do Blender, 121 fluxos gráficos e 25 casos de renderização de materiais/iluminação/personagens na GPU). Os novos testes cobrem materiais locais/compartilhados, PNG portátil, UV, rugosidade/metalicidade e persistência em recuperação/prefabs/exportação.

Dezessete testes de recuperação verificam persistência e isolamento, travas entre processos, atualização atômica, cenas novas/configurações pendentes, ignorar sem alterar originais, arquivos inválidos, falhas de publicação e interrupção real de um processo sem executar destrutores. Onze fluxos gráficos adicionais conferem intervalo, bloqueios, oferta/cancelamento/restauração, gravação explícita, cenas novas, cópias inválidas, modelos ausentes, descarte, falhas de gravação, comando manual, modo isolado e proteção das edições atuais.

As 24 regressões da consolidação da Etapa A acrescentam 11 verificações de destinos/revisões/travas/publicação com restauração, três de revisões das cópias de recuperação, uma de busca portuguesa e nove fluxos gráficos de conflitos, trocas malsucedidas, recentes entre janelas, recuperação antiga e ciclo restaurar → salvar → reabrir → exportar. Falhas de publicação usam bloqueios reais de arquivos no Windows. O seletor nativo é substituído nos testes gráficos; sua interface e os erros específicos do Windows precisam de verificação manual separada.

A T07 acrescenta 29 regressões: 18 de seleção/operações/persistência e proteção do runtime, três gestos coletivos pelo ImGuizmo e oito fluxos gráficos de lista/visão, atalhos, botões, arraste real com encaixe/Esc, propriedades do conjunto, salvar/recuperar/reabrir/exportar e foco. O teste de seleção numerosa usa 1.500 objetos sem impor um tempo artificial de aprovação.

A T08 acrescenta 28 regressões: 21 de composição, ciclos/limites, parentesco com preservação mundial/local, grupos, subárvores, proteção herdada, transformações exatas, colisão, persistência v1/v2 e reimportação; sete fluxos gráficos de criar grupo, árvore/intervalos, trocar/remover pai, manipulador do grupo, desagrupar, copiar/excluir/proteger descendentes e recuperar/reabrir/exportar com malha/raio/colisão concordando.

Onze testes adicionais cobrem o editor: leitura da cena Blender e unidades, salvamento e caminhos Unicode, rejeição de dados inválidos e versões desconhecidas, preservação da gravação anterior, reimportação com ajustes locais, exclusões/duplicatas, caixas transformadas, ritmo natural de animação, salto de 1,25 m com as novas velocidades e identificadores. A interface foi conferida selecionando/duplicando um objeto, salvando, reimportando e iniciando/parando o teste.

Há prévias para conferir o visual com posição e movimento preparados, que encerram automaticamente e podem salvar uma captura:

```powershell
.\Jogar.exe --smoke-test --preview coast --screenshot costa.png
```

Valores de `--preview`: `character`, `walk`, `run`, `walk-side`, `run-side`, `jump`, `jump-cycle`, `run-jump`, `jump-coast`, `jump-edge`, `jump-125`, `slope-jump`, `short-hop`, `air-steer`, `fall`, `coast`, `shore`, `turn`, `slope`, `pivot`, `menu`, `saves`, `save-delete`, `crouch`, `crouch-walk` e `crouch-cycle`. `walk-side` e `run-side` mostram os ciclos em uma vista lateral mais próxima. `jump-cycle` e `run-jump` mostram o salto completo, parado ou correndo, desde o chão até a recuperação da aterrissagem; use 120 quadros para observar toda a sequência. `short-hop` solta Espaço após um toque curto, mostrando a altura menor; `air-steer` troca a direção no ar e para após aterrissar. `jump-coast` solta WASD após a decolagem e permite observar a frenagem suave; `fall` prepara uma queda de 5 m. `jump-edge` começa encostado na plataforma de 1 m, pula segurando a direção e para ao aterrissar sobre ela. `jump-125` usa uma aproximação de corrida para subir no bloco real de 1,25 m; `slope-jump` pula correndo pela encosta e solta Shift na decolagem para conferir a continuidade. `turn` e `slope` preparam uma corrida em curva no plano ou na colina; `pivot` prepara mudanças bruscas de direção ao redor da plataforma de 1 m; `menu` mostra a lista inicial sem ler o save pessoal. `saves` e `save-delete` mostram a lista de partidas e a confirmação de exclusão com dados fictícios em memória, sem ler ou modificar salvamentos. `crouch` mostra o personagem agachado de frente, e `crouch-walk` prepara uma caminhada agachada. `crouch-cycle` alterna agachar/levantar e inclui toques curtos para conferir interrupções; use 180 quadros. A opção exige `--smoke-test` e não altera o início normal do jogo.

Para conferir o ciclo completo da animação, acrescente `--capture-frames pasta`: o teste renderiza **120 quadros a um passo fixo de 1/60 s**, salva uma sequência PNG na pasta escolhida e encerra. Isso permite verificar a alternância dos pés ao longo do tempo, além de conferir poses isoladas.

Para observar o desenho por mais tempo sem exportar cada quadro, use `--smoke-frames 180` junto com `--smoke-test` (de 12 a 3600 quadros). O log informa o tempo médio e máximo dos quadros após o aquecimento, incluindo a espera de sincronização/limite de FPS. São medidas locais da execução, não uma garantia de desempenho em outras máquinas. Sem essa opção, permanecem os 12 quadros normais ou os 120 da captura.

Quem já possui compilador e CMake pode usar diretamente:

```powershell
cmake -S . -B build/local
cmake --build build/local --config Debug
ctest --test-dir build/local -C Debug --output-on-failure
```

Os scripts portáteis foram preparados para Windows x64. O código e o CMake usam a API multiplataforma da raylib, mas outros sistemas ainda precisam de validação.

## Próximas etapas

Na Etapa F, a T28 separou leitura de documentos, seleção, histórico e simulação. A T29 permite descobrir quais objetos usam um arquivo e reparar vínculos de GLB, PNG e WAV, inclusive quando falta um recurso da cena inicial. Consulte o [guia de reparo](docs/inicio-rapido.md#reparar-um-arquivo-movido) e os [contratos do editor](docs/contratos-do-editor.md). A versão 0.50.0 acrescenta mapas normal e ORM e prévia da superfície. [Oficina de materiais](docs/inicio-rapido.md#conferir-um-material-na-cena). O [roteiro da T27](docs/validacao-integrada.md) permanece disponível para validação externa e humana antes da consolidação da versão 1.0.

Referências: [raylib](https://www.raylib.com/), [exemplos oficiais](https://www.raylib.com/examples.html), [CMake](https://cmake.org/cmake/help/latest/), [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw).

A T09 acrescenta 32 regressões: 24 verificações de catálogo, dependências, validação, caixas independentes, ativação, hierarquia, duplicação, apoio, JSON v3, migração v1/v2 e reimportação; oito fluxos gráficos com menu, remoção, caixas numéricas, troca de recurso, histórico, sessão de teste, recuperação e exportação. As capturas conferem o inspetor em 1440×900 e 1100×700; o pacote usa o runtime real.

A T10 acrescenta 40 regressões: 32 de recursos/vínculos, pivô na base, instâncias/IDs, atualização e restauração, valores locais, adições/exclusões, pais preservados, proteção, JSON v4, publicação/revisões e falhas, portabilidade e exportação expandida; oito fluxos gráficos com botões reais, três instâncias, publicação, atualização, restauração/desfazer, conflito, desvinculação, bloqueios e recuperação/exportação.




A T16 acrescenta 37 verificações: 30 de terreno sem GPU, quatro fluxos gráficos do editor e três ensaios de renderização. Cobrem os quatro pincéis, persistência, cancelamento/histórico, terreno e corpos/personagem, colisão/raios, pintura sem reconstruir a física, recuperação/reimportação, exportação e sombras.

A T17 acrescenta 32 verificações: 24 de água/ambiente sem GPU, quatro fluxos do editor e quatro gráficos. Cobrem praia e flutuação em 30/60/144 FPS, limites, velocidades, ponte seca/teto/parede, persistência/recuperação/exportação, modelos naturais, recorte/cores da água e adaptação de natação do rig.

A T18 acrescenta 48 verificações: 41 de áudio sem dispositivo, seis fluxos gráficos de interface e uma integração WASAPI real em silêncio. Cobrem PCM16/arquivos inválidos, limites, panorama e distância, mixagem contínua, vozes/loops/concorrência, passos por distância, salto/água, importação, persistência, prefabs, recuperação e exportação. A audição final e os timbres provisórios aguardam validação do usuário.
