# Editor, projetos e integração Blender

**Referência atual: 0.49.0.** [Verificação, atualização em cópia e recuperação — T26](atualizacao-e-recuperacao.md). Consulte também [Desempenho e inspeção — T25](desempenho.md) e [Compilação e distribuição — T24](distribuicao.md). Comece por [Início rápido](inicio-rapido.md), [Formatos e compatibilidade](compatibilidade.md) e [Consolidação pré-E](consolidacao-pre-etapa-e.md). Este guia preserva o histórico detalhado das funcionalidades por entrega; afirmações específicas de versões antigas devem ser lidas nesse contexto.

## T04 — Interface reorganizada — 0.40.0

**Estado: Concluída.** Entrega adicional da T04 aprovada pelo avanço para a T19. O plano mantém os números existentes.

A referência é a separação do Blender entre áreas de trabalho, hierarquia e propriedades por contexto, descrita no [manual oficial](https://docs.blender.org/manual/en/latest/interface/window_system/areas.html). A engine mantém suas divisórias ancoradas; ainda não oferece janelas destacáveis ou encaixe livre.

### Onde encontrar as ferramentas

| Área | Conteúdo |
|---|---|
| **Projeto**, no topo | Criar/abrir projetos, recentes, recuperação e retorno ao início. |
| **Cena**, no topo | Nova cena, abrir/importar, salvar/salvar como, renomear, exportar e reimportar Blender. **Salvar** também fica visível; **Testar (F5)** continua direto. |
| **Editar**, no topo | Desfazer/refazer, com os atalhos existentes. |
| **Cena**, à esquerda | Hierarquia com mais espaço. Duplicar/Excluir ficam visíveis; **Mais** reúne ocultar, mostrar e bloquear/desbloquear. |
| **Objeto**, à direita | Nome e transformação primeiro; componentes, física, materiais, hierarquia e prefabs abaixo. Selecione um objeto na lista ou visão 3D. |
| **Cena**, à direita | Nome, arquivo e renomeação da cena atual. |
| **Ambiente**, à direita | Céu, direção do sol, iluminação/sombras, terreno, água e modelos naturais. |
| **Jogador**, à direita | Posição inicial, importar/criar personagem, animações e prévia. |
| **Áudio**, à direita | Sons de ações, volume da cena e criação de fontes. Configuração de uma fonte selecionada fica em **Objeto → Componentes**. |
| **Interface**, à direita | Tema, HUD, textos/painéis, menus e inventário configurável desde T23. |
| **Projeto / Recursos**, embaixo | Biblioteca com busca global, filtros, pastas, informações e modos **Lista / Miniaturas**. **Mensagens** reúne diagnósticos. |

As seis abas de propriedades ficam fixas, separadas da rolagem dos campos. Trocar de categoria não modifica a cena nem cria uma ação de desfazer. A última categoria, o modo da biblioteca e as divisórias são preferências do usuário. O editor lê as preferências das versões 1 a 3 como o espaço Cena. A versão 4 guarda os três espaços e reabre o último utilizado.

### Cartões e miniaturas

**Miniaturas** mostra cartões com nome/tipo e prévias reais de PNG. Pastas e demais formatos usam ícones identificados por tipo; ainda não há renderização de miniaturas de modelos 3D. Passe o mouse para ver o caminho completo. Clique seleciona; duplo clique mantém a ação do tipo (pasta/cena/prefab/personagem); GLB estático pode ser arrastado do cartão para a visão 3D, com a mesma prévia/apoio/cancelamento e histórico da lista. Selecionar uma imagem não a atribui automaticamente a um material.

As imagens são carregadas apenas para cartões visíveis, até duas por quadro, reduzidas a no máximo 96 pixels e mantidas em cache limitado a 64 entradas. PNG inválido recebe ícone; a importação/verificação explícita mantém o diagnóstico. **Atualizar** invalida as prévias e relê o catálogo; trocar de raiz libera o cache. Não escreve miniaturas nem altera os recursos originais.

### Medir transições e histórico

Durante **Testar**, atravesse um portal e abra **Inspeção → Recursos**. O painel mostra a última transição concluída, com tempos de leitura e preparo, recursos gráficos, colisões e sessão. O último intervalo inclui a ativação da nova sessão e a substituição do renderizador anterior. Na mesma aba aparecem as quantidades de edições disponíveis para desfazer e refazer. **Quadros** continua mostrando a distribuição dos tempos recentes.

Para reproduzir o ensaio local em Release, rode os dois comandos separadamente, com a compilação encerrada:

~~~powershell
./build/Release/selection_tests.exe
./build/Release/locomotion_course.exe --perfil
~~~

O primeiro mede a variação de memória residente ao guardar 64 edições numa grade de 128 × 128 células e verifica as pilhas nos dois sentidos. O segundo mede a ida e a volta entre Praia e Floresta, a resposta a uma mensagem da janela no Windows e os tempos de quadro das cinco estações do Percurso. O perfil renderiza a 320 × 180 com simulação a 60 Hz. A medição inclui o custo da apresentação e depende da máquina e da carga do sistema.

### Porta que exige uma chave

1. Selecione a chave e abra **Objeto → Coletável**. Em **Definição do item**, digite `chave_porto`. O nome e o ícone continuam sendo os que aparecem no inventário. Para aceitar uma chave reserva, atribua a mesma definição a outra unidade.
2. Na porta, crie uma regra de **Comportamento** com o evento **Interagir**. Em **Item exigido no inventário**, digite `chave_porto`. Acrescente a ação **Trocar cena** e escolha o destino. A condição de estado da regra continua disponível e pode ser combinada com o requisito.
3. Em **Testar**, tente viajar antes de coletar a chave. Colete uma das unidades, salve a partida e carregue. Agora a porta permite viajar. A chave continua no seu slot e a outra unidade continua onde foi colocada.

O requisito compara o identificador completo, inclusive maiúsculas e minúsculas. Deixe o campo da regra vazio para permitir o uso sem item. Cada unidade conserva sua cena e seu ID para que o jogo saiba qual objeto já foi coletado. Saves de projetos anteriores sem esses campos continuam compatíveis. Alterar as regras do projeto segue o controle de revisão dos salvamentos.

### Esculpir o terreno e conferir a margem

Em **Ambiente → Terreno editável**, ative **Editar com pincel**. Mova o ponteiro sobre o solo antes de clicar. O contorno mostra o raio e as cruzes marcam os vértices ao alcance. As cruzes maiores recebem mais influência. Se o raio couber entre os vértices e nenhuma cruz aparecer, aproxime o ponteiro de um vértice ou aumente o raio.

Dentro da área da água, a viewport compara a altura do terreno com o nível da superfície. Percorra uma encosta até a leitura passar de **Acima da água** para **Profundidade**. O indicador azul marca a superfície sobre o ponto submerso. A profundidade usa o terreno naquele ponto. Plataformas, o tamanho do personagem e seu estado de movimento também influenciam a transição para nado em **Testar (F5)**.

### Conferir uma reimportação ou um prefab

Depois de exportar novamente pelo complemento do Blender, abra **Cena → Reimportar Blender**. A prévia identifica os objetos e modelos que entram, mudam ou saem da cena pelo ID. Objetos com nomes parecidos continuam distinguíveis. Confira os campos alterados e escolha **Aplicar** ou **Cancelar**. Uma aplicação pode ser desfeita com **Ctrl+Z**.

Para um objeto vinculado a um prefab, abra **Objeto → Prefab**. Selecione uma propriedade ajustada para comparar o valor da última atualização com o valor local. **Ver instancias no projeto** lista as cenas e raízes que usam a mesma origem. Ao publicar uma propriedade, as outras instâncias recebem a mudança quando forem atualizadas.

### Transformar objetos na viewport

Selecione um objeto e use **M** para mover, **R** para girar ou **E** para escalar. No rodapé da viewport, a legenda indica a ferramenta, o espaço e o pivô. Ao passar o ponteiro sobre uma alça, confira o eixo ou plano indicado antes de arrastar. **Tela** identifica uma alça orientada pela câmera.

Com um objeto, o pivô fica na origem dele. Com vários, fica no centro da caixa que envolve a seleção. Em **Local**, o último objeto selecionado orienta os eixos. A escala de um conjunto é uniforme mesmo ao arrastar uma alça de eixo. Para comparar, arraste, pressione **Esc** durante o gesto e tente outro eixo. Depois de soltar a alça, **Ctrl+Z** desfaz o gesto inteiro.

### Espaços de trabalho

Ao lado de **Salvar**, escolha **Cena** para montar o cenário, **Materiais** para editar a aparência do objeto selecionado ou **Teste** para ampliar a viewport e acompanhar as mensagens. Em Materiais, a aba Objeto apresenta o material logo abaixo do nome. Em Teste, pressione **F5** para jogar e **Esc** para voltar à edição.

Cada espaço lembra as divisórias, a aba do inspetor e a exibição da biblioteca e das mensagens. Você pode trocar de espaço enquanto edita a mesma cena e continuar com a seleção atual.

### Janela e layout

Feche normalmente e reabra o editor: ele restaura posição, tamanho normal e maximização. Fechar enquanto minimizado preserva o estado de restauração, inclusive maximização anterior. Se o monitor mudou, o retângulo é ajustado à área de trabalho mais próxima. A janela conserva um tamanho mínimo de edição; telas menores não fazem parte da validação gráfica desta entrega.

O estado fica por usuário em `%LOCALAPPDATA%/FirstEngine/editor-window.json`, separado de `editor-layout.json`, projetos e cenas. **Interface → Restaurar espaco atual** recupera as divisórias, a categoria e o modo da biblioteca do espaço ativo sem apagar o estado maximizado. Esses dados são preferências de trabalho e não entram no jogo exportado. Dois editores compartilham essas preferências; a última gravação de janela prevalece.

Ensaios automáticos comuns continuam sem usar preferências pessoais. O argumento opcional `--preferences-dir <pasta>` permite um perfil separado para testes de persistência; quando fornecido explicitamente, também funciona com `--smoke-test`.

**Verificação:** 13 adições à suíte: dois casos de layout/migração, sete de estado da janela (incluindo a API Win32 real) e quatro fluxos gráficos para abas/persistência, prévias/cache, cartões/arraste e menus. Interface conferida em 1440×900 e 1100×700. Maximizar → fechar → reabrir também conferido na janela real com perfil isolado. [Acompanhamento e publicação](tarefas.md#t04--reorganização-visual-e-estado-da-janela--0400).

As pendências técnicas da [revisão da Etapa C](revisao-etapa-c.md), incluindo leitura Unicode de recursos, permanecem separadas desta reorganização.

## Revisão da Etapa C — correção dos seletores

**T11/T13: Aguardando validação da correção 0.39.1.** Importar personagem GLB e Importar textura PNG agora separam a pasta inicial do nome do arquivo. Quando a pasta de recursos ainda não existe, o diálogo começa no ancestral existente; cancelar não cria pastas. Abrir/salvar não altera a pasta de trabalho da aplicação. Salvar como e exportação usam o mesmo backend corrigido.

Para conferir, abra um projeto novo, importe um GLB humanoide compatível e um PNG válido e cancele uma segunda escolha. A suíte passou com **749 verificações em 31 grupos**, incluindo 14 casos do diálogo real do Windows; duas seleções também foram conferidas sem hooks pela interface nativa.

**Limitação distinta:** a leitura de PNG em caminho com acentos/Unicode ainda falha nesta configuração. Até a correção de infraestrutura, use recursos em pastas sem acentos. A [revisão da Etapa C](revisao-etapa-c.md) registra essa prioridade, proteção da importação WAV, dependências ausentes, vozes de áudio e melhorias por tarefa. As recomendações adicionais continuam registradas; o usuário autorizou avançar para a T19.

## T18 — Áudio

**Estado: Concluída.** Aprovada pelo encerramento da Etapa C. A revisão e a correção compartilhada acima não iniciam T19.

### Experimentar

Abra o [projeto da paisagem sonora](../assets/audio-demo/Projeto.engine.json) e pressione **F5**. A demonstração contém pássaros e água em duas fontes posicionais, passos de grama/terra, salto, aterrissagem, caminhada rasa, entrada na água e natação. Os sons são sintetizados provisórios para testar as funcionalidades; podem ser substituídos por WAVs próprios. Não define objetivos ou contadores no jogo.

**Propriedades → Áudio → Configurar áudio da cena** habilita volume inicial, superfície sonora do terreno e oito vínculos. Abra uma ação, use **Importar WAV** ou escolha um recurso já presente e ajuste seu volume. Arquivo vazio mantém a ação silenciosa. **Ouvir/Parar** executa uma prévia manual em volume moderado. Abrir um projeto ou selecionar um recurso não inicia reprodução.

**Criar fonte sonora** acrescenta um objeto sem modelo à hierarquia, perto do início do jogador. Selecione-o e configure o componente **Fonte sonora**: arquivo, ativo, repetir, posicional, tocar ao iniciar, volume, distância sem atenuação e alcance máximo. Também é possível adicionar esse componente a um objeto existente pelo catálogo de componentes. Fontes acompanham transformações dos pais e corpos físicos. A marca azul é apenas uma ajuda de edição; a fonte selecionada mostra seu alcance em metros, independente da escala.

O volume posicional cai de forma suave até zero no alcance máximo. A direção da câmera determina os canais esquerdo/direito; fontes estéreo posicionais são reduzidas a mono antes do panorama. Desmarcar **Posicional** conserva o estéreo e torna o som independente da distância. **Tocar ao iniciar** desligado mantém o objeto silencioso na sessão; disparos por eventos configuráveis pertencem à T19. Fontes ocultas apenas para edição continuam ativas no jogo, como os demais componentes.

### Passos e ações

Personagens GLB disparam passos na fase de descida/apoio de cada pé do clipe, acompanhando o ritmo configurado e a velocidade da animação. A detecção usa a trajetória original, antes do IK; reposicionar um apoio em curvas não gera novos passos. Personagens procedurais mantêm a cadência por distância como fallback. Ficar parado, pressionar contra uma parede, nadar ou mover no ar não produz passos terrestres. Ao agachar o som fica mais discreto; pequenas variações de ganho/ritmo evitam impactos idênticos. A [Demonstração integrada](../assets/engine-demo/README.md) usa [gravações CC0](../assets/audio-natural/CREDITS.md), ambientes longos e níveis revisados desde 0.46.1; a paisagem sonora histórica T18 conserva os efeitos de teste. Nos sólidos, a consulta ao apoio físico identifica o objeto sob os pés, ignorando sensores. **Som dos passos nesta colisão** escolhe grama/terra, pedra ou madeira. No terreno, vale a superfície global da cena; a pintura de cores ainda não define materiais sonoros por ponto.

Salto e aterrissagem usam transições da locomoção. Entrada na água ocorre uma vez ao sair do estado seco; caminhada rasa e natação usam seus próprios vínculos. Sons do jogador são não posicionais para manter a audibilidade em primeira/terceira pessoa. Não há marcadores de contato por clip de animação nesta versão.

### Salvar, exportar e volume

Os recursos importados são copiados para **Assets/Audio**, com nome legível e SHA-256 completo. Importar conteúdo idêntico reutiliza o recurso, mesmo com outro nome de origem; conteúdos diferentes com o mesmo nome coexistem. A biblioteca lista WAVs no filtro **Sons**, com taxa, canais, duração e botões de prévia. WAV inválido gera diagnóstico sem substituir a referência anterior.

Configurações seguem salvar/reabrir, desfazer/refazer, recuperação, reimportação Blender e prefabs. Formato de cena v12 acrescenta áudio e superfícies sonoras; cenas anteriores continuam abrindo. Reimportação conserva ajustes e remoções locais de fonte. Exportação valida sons antes de criar o pacote e copia os WAVs usados para a distribuição; o jogo não depende dos arquivos de origem ou do editor.

No **jogo exportado**, **F4** mostra/esconde o painel de volume. **−/+** e **←/→** ajustam em 5%; **M** silencia/reativa. Os controles também funcionam no menu de pausa. Pausar congela a reprodução e reiniciar recria as vozes, preservando o volume escolhido nessa execução. O volume de execução não modifica a cena nem grava preferências entre aberturas. No teste dentro do editor, o volume inicial vem da cena; Esc encerra o teste e interrompe suas vozes.

### Limites e comportamento técnico

- RIFF/WAVE PCM de **16 bits**, mono/estéreo, **8–96 kHz**, até **30 s / 16 MiB** por arquivo. MP3, OGG, float e WAV extensível/comprimido não são aceitos. Blocos desconhecidos válidos são ignorados; cabeçalhos, comprimentos, alinhamento e duplicatas são verificados antes do uso.
- Até **32 clips diferentes / 64 MiB de PCM por cena**, **64 fontes**, **32 vozes simultâneas**. Ao exceder as vozes, a mais antiga é substituída. Loops e conversão para 48 kHz acontecem no mixer; clipping final é limitado ao intervalo válido.
- O dispositivo solicita o número exato de frames PCM ao mixer. A sincronização curta protege apenas vozes e parâmetros: física, arquivos e decodificação ficam fora da thread de áudio. O dispositivo é aberto sob demanda, compartilhado durante seu uso e liberado após interromper os streams.
- Dispositivo ausente gera aviso e mantém a simulação sem som. Recursos ausentes/corrompidos impedem testar/exportar com uma mensagem clara. Importar não remove arquivos ao desfazer uma referência; gerenciamento de recursos sem uso continua fora deste escopo.
- Sem música longa por streaming, oclusão, reverberação, Doppler, variação aleatória de amostras ou canais de mixagem separados. A ilha original mantém seu fluxo anterior; esta integração atende as cenas editáveis e o runtime exportado.

**Validação 0.39.0:** 735 verificações em 30 grupos: 551 sem GPU, 145 fluxos gráficos, 38 ensaios GPU e uma integração com dispositivo WASAPI real em silêncio. A reprodução contínua atende ao tamanho solicitado pelo dispositivo e foi conferida com pausa/retomada e duas saídas independentes. Editor e nova exportação abriram a partir da pasta temporária; o runtime executou 240 quadros. Interface inspecionada em 1440×900 e 1100×700. A audição humana e o ajuste dos timbres provisórios aguardam o usuário.

## T17 — Água configurável e integração do ambiente

**Estado: Concluída.** T17 aprovada pelo pedido de avançar para T18.

### Explorar a margem

Abra o [projeto de margens e água](../assets/water-demo/Projeto.engine.json) pelo [Editor](../Editor.exe) e pressione **F5**. Caminhe até a praia: em água rasa o personagem anda mais devagar; em profundidade suficiente passa a nadar. **WASD** move, **Shift** acelera, **Espaço mantido** eleva um pouco a flutuação e **C** troca a câmera. Volte pela encosta para sair da água. A natação mantém a cabeça acima da superfície; não inclui mergulho controlado/oxigênio. [Demonstração e instruções](../assets/water-demo/README.md).

### Configurar a água

Em **Propriedades → Água e margem**, clique **Adicionar água**. Há uma área retangular por cena, com centro X/Z, tamanho e nível em coordenadas do mundo. Desativar **Água ativa** desliga desenho e locomoção aquática; **Remover água** pode ser desfeito. Defina o retângulo além da margem para evitar que termine no meio da região de natação.

Escolha cores rasa/profunda, opacidade, intensidade e velocidade da ondulação e espuma da margem. As ondas alteram apenas a aparência; o nível usado pela física é constante. Cor e profundidade do fundo modulam a transparência. No terreno de alturas, o recorte/espuma consulta a mesma triangulação da T16, inclusive depois de esculpir ou deslocar a origem; não comprime o fundo na faixa −8/+8 m da ilha antiga. Modelos opacos acima do nível ocultam a superfície por profundidade. A espuma específica da margem consulta o terreno de alturas, sem gerar um mapa de fundo de todos os GLBs.

A água recebe a cor/intensidade de sol e ambiente da cena. Não faz reflexos reais da cena, refração, sombras próprias ou iluminação por fontes pontuais. O desenho ocorre depois dos objetos/personagem, com mistura transparente e sem gravar profundidade. Câmera submersa recebe uma tonalidade aquática; o HUD permanece legível. A água não bloqueia raios, colocação, Apoiar, câmera ou pintura do terreno.

Em **Locomoção na água**, ajuste a profundidade dos pés ao flutuar e velocidades rasa, normal e rápida. Ao aumentar a velocidade normal, o editor eleva a rápida se necessário para manter a configuração válida. O controlador usa sobreposição horizontal da área, imersão e consulta ao fundo sólido; a histerese evita alternância constante na praia. A mola amortecida de flutuação da ilha agora também passa pela cápsula Jolt: paredes/tetos continuam sólidos, pontes acima da água permanecem secas e a encosta da margem permite voltar a caminhar. Segurar Ctrl não mantém o personagem agachado durante a natação.

O manequim embutido usa sua animação de natação existente. Humanoides GLB configurados usam uma adaptação procedural suave sobre o próprio rig, preservando comprimentos e desligando o apoio dos pés enquanto nadam. Não acrescenta um sétimo vínculo/clip à configuração da T13; um clip dedicado de natação pode ser acrescentado em evolução posterior.

### Montar terreno e vegetação

Use os pincéis de **Terreno editável** para manter terra acima do nível, baixar o fundo e suavizar a faixa de transição. Uma margem inclinada é necessária para sair andando; uma parede vertical continua sendo um obstáculo. As ferramentas de terreno e o histórico permanecem iguais aos da T16.

Em **Ambiente natural**, clique **Adicionar árvore** ou **Adicionar rocha**, com um projeto aberto. Os [modelos procedurais próprios](../assets/environment/README.md) seguem as formas arredondadas da ilha e entram na biblioteca do projeto. A instância é apoiada perto do início do jogador; mova/gire/escale com os controles normais, duplique, ajuste materiais ou salve como prefab.

Árvores têm caixa orientada estreita no tronco e copa visual, permitindo passar sob os galhos. Rochas usam a superfície estática real. São objetos comuns, preservados pelas ferramentas já existentes. Não há distribuição automática, instâncias otimizadas, crescimento, vento animado ou ferramenta de pincel de vegetação nesta entrega. O editor precisa da pasta de modelos naturais; a exportação copia os modelos usados para o pacote do jogo.

### Salvar e distribuir

Água e terreno são dados do ambiente, separados do estado da simulação. Salvar/reabrir, histórico, recuperação, reimportação Blender e exportação preservam os parâmetros; reimportação mantém a água local. Prefabs contêm apenas objetos, sem copiar a água da cena. Testar e reiniciar recriam a sessão; parar conserva a edição. Não grava progresso de partida: isso continua na T22.

Cenas com água usam **JSON v11**, com `water.enabled`, `level`, `center`, `size`, `float_depth`, velocidades, cores, opacidade, ondas e espuma. Leitura v1–v11; cenas sem água mantêm versões anteriores conforme seus dados. Valores inválidos e água em formatos anteriores são recusados.

Limites: uma área por cena; tamanho de 1–2.048 m por eixo, nível e centro entre −10.000 e 10.000 m; profundidade dos pés de 0,8–1,3 m; velocidades rasa/normal de 0,25–10 m/s e rápida até 15 m/s, sem ficar abaixo da normal. A ondulação não modifica o colisor ou o nível físico. Corpos dinâmicos ainda afundam: esta entrega implementa a flutuação do personagem, sem empuxo/arrasto de barcos ou caixas, correntes ou ondas físicas. Limites não são garantia de desempenho para áreas máximas.

A ilha original continua usando seu mar e controlador, preservando o jogo existente. A nova demonstração usa terreno, água, vegetação e locomoção nas cenas editáveis/exportadas; não migra automaticamente toda a ilha, inventário ou partidas para o editor. As integrações de mecânicas restantes seguem suas tarefas próprias.


**Validação 0.38.0:** 687 verificações em 28 grupos: 510 sem GPU, 139 fluxos gráficos e 38 ensaios GPU. As 32 adições incluem praia/queda/flutuação em 30/60/144 FPS, configuração de velocidades/área, flutuação mínima com Espaço, ponte seca/colisões submersas, v11/portabilidade/recuperação/reimportação/exportação, recursos de vegetação, interface, recorte/cores e natação do personagem GLB.

## T16 — Terreno editável

**Estado: Concluída.** Aprovada pelo pedido de avançar para T17.

### Começar pelo exemplo

Abra o [projeto de terreno](../assets/terrain-demo/Projeto.engine.json) pelo [Editor](../Editor.exe). A demonstração tem 32 × 32 m, colinas suaves, uma depressão, um caminho pintado e duas caixas físicas. [Controles e disposição](../assets/terrain-demo/README.md).

Em **Propriedades**, role até **Terreno editável** e abra a seção. Ative **Editar com pincel**. Escolha **Elevar**, **Abaixar**, **Suavizar** ou **Pintar**; ajuste raio e intensidade e arraste o botão esquerdo sobre a superfície. O contorno amarelo acompanha o terreno e mostra o raio. Objetos com colisão visíveis à frente bloqueiam o pincel; ele não atravessa esses apoios.

Soltar o mouse confirma **um gesto de histórico**, independentemente de quantos quadros durou. **Esc** cancela o gesto em andamento e restaura as alturas/cores anteriores. **Ctrl+Z** desfaz; **Ctrl+Shift+Z** refaz. Perder o foco ou redimensionar a visão durante um gesto cancela a alteração. A cópia de recuperação espera o gesto terminar.

Botão do meio, Shift+meio e scroll continuam orbitando, deslocando e aproximando a câmera. **Home** enquadra a cena incluindo o terreno. Desative **Editar com pincel** para selecionar/manipular objetos normalmente. Nenhum atalho existente foi substituído. **F5** testa a cena; personagem, câmera, apoio dos pés, caixas e gatilhos usam a superfície física. Parar o teste preserva a edição.

### Criar e configurar

Cada cena pode ter **um terreno**, configurado no ambiente, independente da lista de objetos. Remova ou desloque o piso sólido que ocuparia o mesmo lugar: superfícies sobrepostas dificultam a edição e o contato físico.

Sem terreno, configure **células por eixo** e **espaçamento** e clique **Criar terreno**. O padrão é 64 × 64 células de 0,5 m: 32 × 32 m, com 65 × 65 vértices. A grade fica centrada no mundo; a **Origem do terreno** desloca o canto mínimo X/Z e a altura de referência. O terreno permanece horizontal, sem parentesco, rotação ou escala de objeto. Dimensões são escolhidas antes da criação; ainda não há reamostragem/redimensionamento da grade existente. Remover terreno pode ser desfeito.

O raio do pincel vai de 0,25 a 16 m. A intensidade de elevar/abaixar é em metros por segundo; suavizar/pintar usa uma taxa de mistura. Se o pincel for menor que o espaçamento, pode não alcançar um vértice: aumente o raio ou comece com uma grade mais densa. O relevo tem transição suave na borda do pincel; suavizar consulta uma cópia das alturas anteriores, evitando depender da ordem dos vértices.

**Pintar** mistura cores por vértice, com Grama/Terra/Areia/Rocha e cor personalizada. A mistura fica em ponto flutuante no documento; a GPU recebe cores interpoladas na malha. Ainda não são materiais/texturas em camadas. Pintar não altera a altura ou reconstrói a colisão.

### Física, desenho e persistência

Alturas e cores pertencem ao documento de cena. A malha usa normais suaves e a mesma divisão de cada célula em dois triângulos empregada pela colisão Jolt e pelos raios do pincel/colocação. Participa da iluminação e das sombras compartilhadas. Alterar alturas invalida a geometria física; alterar cores atualiza apenas o desenho. Dados não dependem do Blender ou de arquivos auxiliares gerados.

**Salvar**, **Salvar como**, recuperação e exportação preservam a grade inteira. Reimportar uma cena Blender mantém o terreno local. Prefabs continuam representando objetos: o terreno pertence à cena e não é incluído no prefab. Cada sessão de teste constrói sua colisão independente. Salvar/exportar durante um teste usa os dados de edição; não grava o estado temporário dos corpos.

Cenas com terreno usam **JSON v10**, com `terrain.cells`, `spacing`, `origin`, `heights` e `colors`. O editor lê v1–v10; cenas sem terreno continuam usando os formatos anteriores conforme seus componentes. Amostras truncadas, cores fora de 0–1, alturas não finitas e dados de terreno em versões anteriores são recusados.

Limites: 4–128 células por eixo, espaçamento 0,25–4 m, alturas relativas de −100 a 100 m e origem entre −10.000 e 10.000 m por eixo. A grade máxima tem 16.641 vértices e 32.768 triângulos; conta como um corpo estático no orçamento físico da cena. A geometria é reconstruída quando muda; não há LOD, chunks ou otimização para mundos grandes nesta entrega. Esses limites são guardas, sem promessa de FPS.

O terreno é uma superfície de alturas, sem espessura lateral, cavernas, túneis ou paredes verticais. Não inclui escultura durante a partida, importação de heightmaps, vegetação ou água configurável. A ilha original conserva seu terreno anterior; integração do ambiente continua na T17.

**Validação 0.37.0:** 655 verificações em 27 grupos: 486 sem GPU, 135 fluxos gráficos e 34 ensaios na GPU. As 37 adições incluem 30 testes CPU, quatro fluxos do editor e três gráficos: pincéis/limites, pintura e elevação em 30/60/144 FPS, raios/diagonais/origem, cápsula/corpos no terreno, versão/portabilidade/reimportação/recuperação, criar/pincelar/cancelar/desfazer/refazer/salvar/reabrir/remover/testar/exportar, invalidação de cache, cores na GPU e sombras. Seletores nativos continuam simulados; exportação dentro do Blender continua com a ressalva registrada na T13.


## T15 — Corpos físicos, gatilhos e camadas de colisão

**Estado: Concluída.** Aprovada pelo pedido de avançar para T16.

### Testar a demonstração

Abra o [projeto do laboratório de física](../assets/physics-lab/Projeto.engine.json) pelo [Editor](../Editor.exe) e pressione **F5**. **F3** mostra/oculta o diagnóstico físico, com corpos dinâmicos, quantidade acordada e os últimos eventos de entrada/saída. Os eventos são diagnóstico, sem objetivos ou missões. [Posição dos exemplos e controles](../assets/physics-lab/README.md).

Há nove corpos: caixa leve de 2 kg, pesada de 80 kg, caixa com quique, caixa roxa que o jogador atravessa por filtro, gravidade zero, caixa que cai dentro de uma área e três caixas empilhadas. Duas áreas invisíveis detectam jogador/objetos. A física também funciona no jogo exportado, com **F3** no mesmo controle; o executável original da ilha conserva seu fluxo anterior.

### Corpo físico

1. Selecione um objeto com **Colisão** por caixa sólida. Em **Componentes → Adicionar componente**, escolha **Corpo físico**. Não exige Modelo: um colisor manual pode existir sem desenho.
2. Um novo corpo usa **Caixa orientada**. A camada inicial é **Objetos** quando o filtro ainda é o padrão; filtros personalizados são preservados.
3. Ajuste **Massa**, **Multiplicador de gravidade**, **Atrito**, **Restituição (quique)**, amortecimento linear/angular e velocidade inicial em coordenadas do mundo. **Travar rotação** mantém a orientação, permitindo deslocamento.
4. **Simular corpo dinâmico** desmarcado conserva a forma como estática. Desligar **Colisão ativa** retira o corpo da física; desligar **Modelo ativo** altera somente o desenho.
5. Use **Testar (F5)**. Caixas caem, giram, entram em repouso e acordam com contato/impulso; a cápsula do personagem pode empurrá-las. Uma forma interna menor dá presença física ao jogador para os corpos em queda.

O objeto preserva seu pivô visual mesmo com centro de colisão manual. Filhos apenas visuais/luzes acompanham o movimento. Corpos não podem ter descendentes com colisão, nem formar corpos aninhados. Pais de um corpo exigem escala uniforme e transformação sem cisalhamento; essas restrições são validadas antes de aplicar a edição. Corpos dinâmicos usam caixas orientadas de 2 cm a 100 m por eixo; malhas continuam estáticas. Remova o Corpo físico antes de remover a Colisão ou convertê-la em gatilho.

Massa: 0,05–10.000 kg; gravidade: multiplicador 0–4; atrito: 0–2; restituição: 0–1; amortecimentos: 0–10; módulo da velocidade inicial: até 100 m/s. A gravidade dos corpos usa 9,80665 m/s². Alterar massa muda a resposta ao impulso, sem alterar a aceleração de queda. Detecção contínua de colisão é usada nos corpos; a tolerância de penetração é 2 mm, em vez dos 2 cm padrão que os ensaios iniciais identificaram no repouso.

### Gatilhos e camadas

No inspetor, abra **Gatilhos e camadas**, abaixo da forma de colisão. **Área de detecção (gatilho)** transforma uma caixa sem Corpo físico em volume de sobreposição. Ela não bloqueia personagem, câmera, apoio dos pés ou raios de colocação. O Modelo continua independente: desligue-o para uma área invisível. **Visualizar colisões** desenha sensores em roxo e sólidos em azul.

O diagnóstico **F3** mostra **Entrou/Saiu: participante / área**. Permanecer dentro não repete a entrada; múltiplos contatos com a mesma forma são agrupados. Jogador e corpos usam seus volumes reais na consulta. Há até 64 eventos recentes e 4.096 pares de sobreposição simultâneos. As áreas podem detectar objetos sólidos estáticos se a máscara incluir sua camada; não geram pares entre duas áreas. A ativação padrão usa camada **Gatilhos**, detectando **Jogador** e **Objetos**.

Cada colisor tem uma camada e uma máscara **Interage com**. São oito camadas fixas: Mundo, Objetos, Jogador, Gatilhos e Camadas 4–7. A camada é uma etiqueta de filtro, sem mudar se o corpo é estático/dinâmico. Um contato só acontece quando **os dois lados** permitem a camada um do outro. A máscara vazia desliga essas interações, sem desligar a gravidade. O personagem usa Jogador; câmera e pés respeitam os filtros dele. O comando de edição **Apoiar** continua considerando todas as superfícies sólidas ativas, independentemente das máscaras do jogador; sensores não são apoios.

A caixa roxa do laboratório demonstra um filtro: usa Camada 4 e permite Mundo/Objetos, mantendo o contato com o chão e outras caixas, enquanto o personagem passa por ela. As camadas 4–7 ainda não têm nomes personalizados por projeto.

A detecção dos gatilhos é por sobreposição nos subpassos, sem varredura de toda a trajetória. Um objeto muito rápido que atravesse completamente uma área estreita entre duas consultas pode não gerar evento; use áreas mais largas nesse caso. Os eventos ainda não acionam portas/scripts automaticamente: a ligação com ações pertence à T19.

### Edição, simulação e persistência

A sessão cria seu próprio mundo Jolt, separado do snapshot de edição e de outras sessões. Os corpos avançam em passos fixos de **1/120 s**, com limite de avanço de 0,1 s por atualização para evitar saltos grandes ao recuperar uma janela. O personagem conserva sua integração e os controles de salto da T14. Corpos, sombras, câmera, pés e gatilhos usam a pose física corrente; não há interpolação visual de corpos entre passos nesta entrega.

**Parar o teste**, **iniciar outro teste** ou **reiniciar no jogo exportado** reconstrói a simulação a partir das posições salvas. Salvar/recuperar/exportar usa a autoria, preservando massa, filtros, velocidade inicial e componentes; não incorpora posições, velocidades ou eventos temporários da simulação. Saves de progresso físico continuam para T22. A exportação prepara os corpos antes de publicar a pasta, preservando destinos anteriores em caso de erro.

A cena usa **v9** quando contém Corpo físico, sensores, filtros personalizados ou o marcador de remoção local de um corpo, inclusive nas bases dos prefabs. O editor lê v1–v9; cenas sem esses dados mantêm os formatos anteriores. Formas antigas preservam seus filtros padrão. Campos de v9 em versão anterior e valores/camadas inválidos são recusados. Ajustes e remoções locais acompanham histórico, reimportação e atualização de prefab; restaurar a origem retoma os parâmetros da fonte.

Limites: 256 componentes Corpo físico e 128 gatilhos por cena, incluindo desativados; 4.096 colisores ativos mais a presença interna do jogador. Limites de malha da T14 permanecem. O trabalho físico é executado na CPU com um sistema de jobs em uma thread, adequado a esta primeira integração; estes limites não são promessa de FPS. Continua usando [Jolt 5.7.0 fixado por SHA-256](../cmake/PhysicsDependency.cmake), com [licença MIT](../tools/runtime/Licenses/Jolt-MIT.txt) no runtime/exportação. [Referência oficial sobre corpos, massa e filtros](https://jrouwe.github.io/JoltPhysics/).

**Validação da versão 0.36.0:** 618 verificações em 26 grupos: 456 sem GPU, 131 fluxos de editor e 31 ensaios na GPU. As 48 adições incluem 39 ensaios de física CPU, seis fluxos de interface e três gráficos. Cobrem queda/repouso em 30/60/144 FPS, gravidade/massa/impulso, despertar, empilhamento, queda rápida/piso fino, rotação, atrito/quique, filtros dos dois lados, sobreposição por cápsula, corpo caindo sobre o jogador, empurrar caixas, eventos sem repetição/limites, sessões independentes, pivô/hierarquia, v9, dependências, persistência/recuperação/prefab/reimportação/exportação, edição protegida, renderização e sombras em poses simuladas.

Ainda não inclui formas dinâmicas além de caixas, corpos compostos, juntas, plataformas cinemáticas, ragdoll, remoção/adição de corpos durante a partida, matriz/nome de camadas editável por projeto, scripts de reação ou salvamento de progresso físico. T16 continua separada.

## T14 — Colisão com formas e superfícies reais

**Estado: Concluída.** Aprovada pelo pedido de avançar para T15.

### Experimentar sem montar uma cena

Abra [Projeto.engine.json](../assets/physics-demo/Projeto.engine.json) pelo [Editor](../Editor.exe) e pressione **F5**. A cena inclui rampa de 30°, relevo ondulado, passagem com vão livre, parede girada e blocos de 25, 50, 75 e 125 cm. Veja a [posição dos exemplos e controles](../assets/physics-demo/README.md). O pacote exportado usa o mesmo controlador e os mesmos dados de colisão.

### Configurar a colisão de um objeto

1. Selecione o objeto e abra **Propriedades → Componentes**. Adicione **Colisão** se necessário.
2. Em **Colisão estática → Forma da colisão**, escolha:
   - **Caixa alinhada (legado):** mantém o volume ampliado das cenas anteriores, alinhado aos eixos do mundo.
   - **Caixa orientada:** acompanha rotação, escala e hierarquia. É uma boa opção para blocos, paredes e rampas retas. **Ajustar ao modelo** usa os limites locais, sem reproduzir seus detalhes.
   - **Malha estática (triângulos):** acompanha os vértices reais do GLB, preservando rampas, curvas, vãos e aberturas. Exige o componente Modelo; Ajustar ao modelo fica obrigatório. Centro/dimensões manuais não se aplicam a essa forma.
3. **Colisão ativa** liga/desliga apenas a física. Desativar o Modelo não desliga seu colisor; ocultar no editor continua sendo somente uma preferência de edição.
4. **Visualizar colisões** mostra em azul a caixa efetiva ou os triângulos da malha. O limite laranja/amarelo da seleção serve para enquadramento e seleção, podendo ser maior que a superfície física.
5. Use **Testar**, **Salvar** e **Exportar jogo**. Desfazer/refazer, recuperação, prefabs e reimportação preservam a escolha da forma.

As cenas anteriores conservam a forma legada. Alterar uma caixa para orientada ou malha é uma decisão explícita; componentes de colisão recém-adicionados pelo menu começam orientados. Uma caixa continua sendo uma aproximação: para um arco ou relevo curvo, escolha **Malha estática**. A engine usa a geometria inteira do recurso, sem deduzir colisão a partir da transparência de uma textura.

O comando **Apoiar** varre os limites do objeto/conjunto contra as superfícies novas e exclui a própria seleção; isso evita apoiar uma peça no topo da caixa envolvente de uma rampa. O volume da peça movida ainda é seu limite alinhado ao mundo, sem encaixe automático pela forma completa nem rotação para acompanhar o solo. Sem apoio físico, permanece o plano de construção Y=0. O arraste usa raios sobre as superfícies; as caixas orientadas concordam com a física. O comportamento histórico de colocação nos triângulos foi mantido para caixas legadas ajustadas ao modelo, que continuam aproximadas no jogo.

### Movimento e base física

A solução escolhida foi **Jolt Physics 5.7.0**, fixada por versão e SHA-256 em [PhysicsDependency.cmake](../cmake/PhysicsDependency.cmake), compilada estaticamente para CPU, com base SSE2, sem exigir instalação no computador que recebe o jogo. O [controlador CharacterVirtual](https://jrouwe.github.io/JoltPhysics/class_character_virtual.html) oferece varredura, deslizamento, tratamento das junções entre triângulos, degraus e inclinações. Isso reduz o volume de algoritmos próprios e prepara a base da T15. A licença MIT acompanha o runtime e o pacote exportado.

- Cápsula do jogador: raio de 30 cm, altura de 1,80 m; agachado, 1,30 m. Altura visual da T13 continua independente.
- Degraus de até 50 cm permitem subir andando se houver espaço e apoio. A ponta arredondada não permite acumular subidas artificiais para escalar um degrau de 75 cm.
- Inclinações caminháveis: até 48°. Encostas mais íngremes bloqueiam a subida e permitem queda/deslizamento por contato.
- Acompanhamento de pequenas descidas de até 18 cm mantém contato com rampas sem colar o jogador a uma borda distante. Não há subida automática de degraus durante o salto.
- Impulso, gravidade, salto variável, controle no ar, buffer e tolerância de borda existentes continuam no controlador. A cápsula resolve o deslocamento calculado, sem aplicar gravidade duas vezes. O salto de corrida continua alcançando o bloco de 1,25 m.
- Pés, câmera em terceira pessoa e raios de interação consultam a mesma superfície estática, sem usar seus limites envolventes como piso/parede. A câmera reserva 18 cm por varredura de esfera.
- A simulação conserva subpassos máximos de 1/120 s. Foram exercitados 30/60/144 FPS; isso não é uma medição de desempenho em cenas máximas.

A [CollisionWorld](../src/engine/CollisionWorld.hpp) é um snapshot CPU compartilhado. A prévia reutiliza o mundo sem reconstruí-lo a cada quadro; alterações de geometria, transformações e opções invalidam esse cache. Caixas orientadas preservam inclusive o cisalhamento provocado pela hierarquia usando seus oito cantos transformados. Malhas são preparadas com os mesmos vértices e transformações de nós GLB utilizados pelo renderizador.

A ilha original mantém seu fluxo anterior de terreno, água, caixas e partidas; esta entrega integra a solução nova às cenas editáveis e exportadas. A T16 introduzirá dados/ferramentas de terreno no editor; por enquanto, relevo editável externamente entra como GLB estático.

### Formato, limites e validação

O editor lê cenas **v1–v8**. Grava **v8** quando há caixas orientadas/malhas, inclusive em bases de prefab; cenas sem essas formas continuam nos formatos anteriores conforme seus dados. O campo `shape` foi acrescentado às opções do colisor existente, sem criar dois componentes concorrentes. Arquivos antigos não são modificados ao abrir. Formas desconhecidas e dados novos declarados numa versão anterior são recusados.

Limites: 4.096 corpos estáticos ativos, 250 mil triângulos por recurso de colisão e um milhão por cena, contando instâncias. GLBs estáticos continuam limitados a 64 MiB. Triângulos degenerados são eliminados; malha sem área útil é recusada. Recursos inválidos/ausentes impedem iniciar o teste ou exportar com mensagem; exportação não publica uma pasta incompleta. Esses limites contêm o custo de preparação, sem prometer uma taxa de quadros para a cena máxima.

**570 verificações em 25 grupos:** 417 sem GPU, 125 fluxos gráficos e 28 ensaios de renderização. A T14 acrescenta 28 testes de colisão CPU, dois de apoio, quatro fluxos de editor e três ensaios GPU. Cobrem rampas, curvas, vãos reais, caixas giradas/cisalhadas, tetos/agachamento, degraus, salto, paredes finas, deslizamento, reinício/restauração, câmera, v8/compatibilidade, persistência, prefab, portabilidade, cache e exportação. Os ensaios gráficos conferem normais/alturas dos raios entre CPU e GPU e o apoio dos pés no manequim sobre uma rampa.

Ainda não inclui corpos dinâmicos, plataformas móveis, gatilhos, camadas editáveis, colisores animados ou ragdoll. Formas de cápsula para objetos genéricos e malhas simplificadas dedicadas podem ser ampliadas depois; nesta entrega a cápsula é o volume do jogador. T15 permanece separada.

## T13 — Personagens e animações como recursos

**Estado: Concluída.** Aprovada pelo pedido de avançar para T14. O jogador das cenas editáveis agora pode usar um **GLB humanoide com malha, esqueleto, materiais e clipes no mesmo arquivo**, sem recompilar para trocar o recurso ou configurar as animações.

### Experimentar com o manequim existente

1. Abra [Editor.exe](../Editor.exe) e crie/abra um projeto.
2. Role **Propriedades** até **Personagem e animações**, abaixo de Iluminação e sombras. A seção pode ser recolhida.
3. Clique em **Criar recurso do manequim**. A engine cria uma cópia GLB editável do manequim Mixamo já convertido, com 20 ossos, 31.604 vértices e sete clipes. Não exige os FBX originais nem uma instalação do Blender.
4. Ative **Mostrar prévia na cena**, escolha o estado e use **Enquadrar prévia**. O personagem aparece no início do jogador, sem acrescentar uma malha estática à lista de objetos.
5. Ajuste os vínculos/ritmos, salve e use **Testar (F5)**. O pacote de **Exportar jogo** utiliza o mesmo recurso e configurações.

**Usar personagem padrão embutido** volta ao visual/animações anteriores. Desfazer/Refazer recupera a escolha e os ajustes; a cópia GLB importada permanece no projeto. A ilha original continua com o personagem embutido, sem mudança de seus controles, física ou animações.

### Importar e reutilizar outro personagem

Use **Importar personagem GLB**, com um projeto aberto. O recurso é validado sem GPU, copiado para **Assets/Characters** e conferido também no carregamento gráfico antes de ser atribuído. O nome interno usa SHA-256 e termina em **.character.glb**; conteúdo idêntico reutiliza o arquivo e preserva a configuração já atribuída. Um segundo modelo cria outro recurso e inicia vínculos sugeridos, que devem ser conferidos.

A biblioteca tem filtro **Personagens**, informações de ossos/clipes, **Usar no jogador** e atribuição por duplo clique. A classificação dos arquivos do projeto usa a terminação **.character.glb**; para um GLB animado com outro nome, use o botão de importação. Recursos de personagem são separados dos GLBs estáticos: arrastar uma malha estática continua sendo o fluxo da T03.

Depois de importar, a origem externa pode ser removida. Cancelar o seletor, rejeitar um arquivo ou falhar ao carregar mantém a cena e o recurso anterior. **Recarregar recurso** relê o arquivo selecionado quando necessário; não há vigilância/reimportação automática de personagens. Restaurar um arquivo ausente pode ser feito reimportando seu conteúdo original.

### Estados, ritmo e transições

| Estado | Sugestão no manequim | Reprodução no jogo |
|---|---|---|
| Repouso | Idle | Ciclo, quando parado |
| Caminhada | Walk | Ciclo ajustado à velocidade horizontal |
| Corrida | Run | Ciclo ajustado à velocidade horizontal |
| Salto | Jump | Fases ligadas à subida/descida física, sem repetir o salto |
| Agachado parado | CrouchIdle | Ciclo com limite visual de altura |
| Agachado andando | Walk | Adaptação de altura/apoio; prefira um clip próprio quando disponível |

Cada estado tem um seletor de clip e **Ritmo**, entre 0,1× e 3×. **Transição**, de 0,02 a 1 segundo, define a mistura entre estados. A interpolação usa transformações locais e reconstrói a hierarquia, preservando comprimentos dos membros. O apoio dos pés limita alcance, solta apoios em curvas e mantém a orientação de tornozelo capturada após resolver a perna.

**Caminhada ref.** e **Corrida ref.** calibram a passada em metros por segundo e a faixa de troca entre os dois estados, sem alterar a velocidade física. Para desacelerar uma caminhada visualmente apressada, reduza seu **Ritmo** ou aumente a referência de caminhada. Os valores iniciais são 1,8 e 4,8 m/s.

Em **Fases do salto no clip**, ajuste Decolagem/Ápice/Pouso como frações de 0 a 1. A física continua sendo responsável pela trajetória; o clip acompanha suas fases. O deslocamento horizontal de raiz é removido e a subida capturada não soma um segundo impulso ao salto.

**Altura visual** normaliza o modelo entre 1,5 e 2,1 m; **Frente** corrige sua orientação e **Ajuste vertical** ajuda no contato. Esses controles alteram a malha: **a cápsula física continua com 1,80 m em pé**. Mantenha a altura compatível com ela. **Apoiar pés no chão** usa as superfícies físicas atuais, ainda aproximadas por caixas nas cenas editáveis. Colisão precisa com rampas/malhas pertence à T14.

O manequim inclui CrouchDown e CrouchUp, além dos clipes usados nas sugestões. Esta entrega usa mistura entre seis estados; não contém um grafo visual de animações ou regras arbitrárias de eventos. Sem um clip próprio de caminhada agachada, o movimento usa o vínculo escolhido com adaptação de altura/IK; um clip específico melhora a postura.

### Prévia sem alterar o salvamento

**Mostrar prévia na cena**, **Reproduzir prévia**, seletor de estado, barra de tempo e **Enquadrar prévia** são controles da sessão, sem marcar a cena ou criar histórico. A barra usa a duração efetiva do clip; a reprodução da prévia repete o trecho, inclusive ao inspecionar o salto. Isso não faz o salto do jogo repetir.

Em **Clip livre (somente prévia)** é possível inspecionar qualquer clip do arquivo, inclusive os que não estão ligados a estados. Essa visualização não muda vínculos e mostra a pose capturada sem o ajuste de pés; **Seguir estado** retorna à configuração do jogador. Ao reabrir, ative Mostrar prévia se quiser desenhar o personagem durante a edição. O modo Testar continua bloqueando alterações de autoria.

### Fluxo pelo Blender

O [complemento First Engine Bridge](../tools/FirstEngine-Blender.zip), versão 0.2.0, acrescenta **Exportar personagem GLB** ao painel First Engine. O botão anterior de exportação de cena estática permanece independente.

1. Importe/prepare o humanoide no Blender. Para FBX Mixamo, reúna os clipes compatíveis como Actions ou faixas NLA no **mesmo esqueleto**. Nomeie os clips de forma curta e distinta. A engine não faz retarget entre esqueletos diferentes.
2. Use nomes de ossos Mixamo: Hips, Head e Right/Left UpLeg, Leg e Foot. Prefixos como `mixamorig:` são reconhecidos. Use rotação/escala apropriadas à exportação, escalas unitárias nos ossos e quatro influências normalizadas por vértice.
3. Use imagens PNG para os materiais. Selecione a armature ou uma malha vinculada e escolha **Exportar personagem GLB**. O complemento exporta a armature e suas malhas, com skins/animações e amostragem, sem compressão; usa Actions ou NLA conforme os recursos/opções disponíveis na versão instalada.
4. Importe o resultado pelo painel de personagens da engine e confira os seis vínculos e a prévia antes de testar. Também pode usar o exportador glTF padrão do Blender: GLB, skins, animações amostradas e imagens embutidas.

O complemento preserva seleção, objeto ativo, modo de edição/pose e arquivo anterior se a exportação falhar. A gravação só publica o GLB após concluir o temporário. **Validação disponível:** sintaxe e quatro ensaios com um substituto de `bpy` conferem opções, Actions/NLA, seleção/modo e falhas de publicação. A operação do exportador real dentro do Blender ainda precisa de validação manual; os testes da engine usam GLBs reais gerados a partir dos recursos existentes, incluindo uma variante texturizada.

### Limites e persistência

- Um jogador visual por cena, com um esqueleto humanoide de **8–128 ossos**; não é um sistema de NPCs ou importação universal de rigs/FBX.
- GLB autocontido até **32 MiB**, um skin, até **16 partes de malha e 16 materiais**, **100 mil vértices/150 mil triângulos**; até 65.535 vértices por parte e quatro influências por vértice.
- De **1 a 24 clips**, nomes únicos de até **31 bytes**, canais TRS LINEAR/STEP, até 120 segundos por clip e orçamento de **64 MiB** para poses reamostradas a 60 Hz. Sem morph targets, escala animada, compressão ou canais de objetos externos ao esqueleto.
- Até **8 PNGs embutidos**, cada um com no máximo **16 MiB e 4096×4096**, somando até **128 MiB descomprimidos** por personagem. Cor/textura-base e recorte alfa são preservados; mapas normal/ORM e edição de materiais do jogador pelo inspetor não foram acrescentados. Edite esses materiais no Blender.
- **JSON v7** quando há configuração de personagem; leitura preservada para v1–v7. Sem esses dados, continua usando v3/v4/v5/v6 conforme os recursos existentes. O documento mantém o limite de 16 MiB.
- Configurações acompanham salvar/reabrir, histórico, recuperação, cópia portátil, reimportação Blender e exportação. O pacote recebe o GLB completo, sem depender da imagem/FBX de origem. Prefabs não impõem o personagem global à cena de destino.

**Verificação:** 533 verificações em 24 grupos: 387 sem GPU (incluindo quatro da ponte simulada), 121 fluxos gráficos e 25 casos de renderização de materiais/iluminação/personagens na GPU. A T13 acrescenta 13 casos de dados/integrações, sete fluxos do editor, nove ensaios gráficos e quatro da ponte. Cobrem troca de modelo/textura, vínculos/ritmo, prévia livre, escala, membros em curvas em 30/60/144 FPS, apoio, salto, falhas, persistência e portabilidade. O processo de geração do GLB está em [export-editable-mannequin.py](../scripts/export-editable-mannequin.py); a origem continua sendo o manequim Mixamo fornecido pelo usuário.

## T12 — Iluminação e sombras no editor e no jogo

**Estado: Concluída**, aprovada pelo pedido de avançar para T13. Abaixo estão os recursos da entrega original; o estado atual está no [plano de tarefas](tarefas.md). Os controles usam o mesmo renderizador na edição, **Testar (F5)** e pacote exportado.

### Sol e ambiente

Em **Propriedades → Ambiente**, mantenha **Início do jogador**, **Direção da luz** e **Céu** como antes. A direção aponta da cena **para o sol**; seu comprimento não altera a intensidade. A cor do céu altera o fundo; **Cor ambiente** é que controla a iluminação ambiente dos objetos.

Na seção **Iluminação e sombras**, clique em **Ativar iluminação editável**. Surgem **Sol ativo**, **Cor do sol**, intensidade solar, **Cor ambiente** e intensidade ambiente. Clique na amostra de cor para abrir o seletor. A ativação mantém as intensidades anteriores e habilita sombras médias; **Restaurar iluminação legada** retira as configurações globais e desliga as sombras. Luzes pontuais adicionadas aos objetos permanecem independentes desse botão. Use Desfazer/Refazer para recuperar configurações.

### Sombras do sol e qualidade

| Qualidade | Mapa | Armazenamento nominal de profundidade, estimado a 32 bits |
|---|---|---|
| Desativadas | Nenhum | Nenhum mapa mantido |
| Baixa | 1024 × 1024 | 4 MiB |
| Média | 2048 × 2048 | 16 MiB |
| Alta | 4096 × 4096 | 64 MiB |

**Cobertura** define a largura de uma região quadrada de sombras ao redor do alvo da câmera, entre **8 e 200 m**. A região acompanha a câmera do editor/jogador: cobertura maior alcança mais objetos, com menos detalhe por metro. O mapa tem projeção ortográfica, estabilização por texel, filtro PCF de 3×3 e transição nas bordas. Não há cascatas ou cobertura ilimitada.

**Força** controla quanto a sombra reduz a luz solar, sem apagar a luz ambiente ou as luzes pontuais. Em **Ajustes de contato**, **Bias** e **Afastamento** ajudam a reduzir marcas de autosombra; valores altos podem afastar a sombra do contato. O sol pode apontar verticalmente sem produzir uma câmera inválida.

Modelos ativos projetam/recebem sombras do sol; o personagem também participa, inclusive como emissor de sombra na primeira pessoa. O passe usa as transformações mundiais da hierarquia e normais por inversa transposta para escalas não uniformes. PNGs e materiais do GLB respeitam o recorte de alfa já usado no desenho. Objetos ocultos no editor deixam de emitir luz/projetar sombra **na edição**; continuam presentes no teste/exportado. Desativar Modelo retira a malha também do jogo; a ativação de sua Luz pontual é independente.

O rodapé da seção informa resolução, quantidade de malhas estáticas submetidas e tempo de submissão do último passe pela **CPU**. Não é uma medição de tempo da GPU ou garantia de FPS. O mapa só é recriado quando a qualidade muda e é liberado ao desligar sombras/sol. Se a GPU recusar o mapa, a cena continua iluminada sem sombras e o painel apresenta aviso; reduza a qualidade ou desative/reative para tentar novamente.

### Luz pontual como componente

1. Selecione um objeto ou crie um **Grupo** vazio.
2. Em **Componentes → Adicionar componente**, escolha **Luz pontual**. É opcional, sem dependência de Modelo ou Colisão. A raiz vinculada de prefab continua protegida: use um filho.
3. Configure **Luz ativa**, **Cor da luz**, intensidade (**0–16**) e alcance (**0,1–100 m**).
4. Mova o objeto com os controles de transformação. A luz fica em sua origem e acompanha posição/rotação dos pais. O alcance é medido em metros mundiais e não aumenta com a escala do objeto.
5. Uma esfera pequena identifica a fonte na edição; selecioná-la mostra o alcance. **Remover Luz pontual** preserva os demais componentes e os filhos. Ocultação/bloqueio, histórico e o modo de teste respeitam as proteções existentes.

São permitidas até **16 luzes pontuais por cena**, incluindo componentes desativados. A contribuição diminui suavemente com a distância e chega a zero no alcance. É uma aproximação artística, sem unidades fotométricas: luzes pontuais **não projetam sombras** nesta entrega. Também não foram implementados spots, várias luzes direcionais, iluminação indireta, HDR, tone mapping ou PBR completo. Intensidades altas podem saturar a saída de cor atual.

### Dados e integrações

O editor lê **cenas v1–v6**. Luzes/configurações novas usam **v6**; documentos sem esses dados continuam usando v3/v4/v5 conforme componentes, prefabs e materiais existentes. Cenas antigas mantêm a iluminação anterior sem sombras até a ativação explícita; abrir não regrava o original. Use executáveis atuais para abrir v6. O limite do documento permanece 16 MiB.

Sol, ambiente e qualidade são propriedades da cena. Luz pontual é um componente do objeto e acompanha duplicação, hierarquia, salvar/reabrir, recuperação, reimportação e prefabs. A atualização preserva ajustes/remoções locais do componente inteiro; restaurar origem repõe o componente publicado. Prefabs não substituem o ambiente da cena de destino. O pacote exportado conserva as configurações de luz/sombra e usa o mesmo runtime compartilhado; alterações de autoria continuam bloqueadas durante Testar.

**Referência técnica:** implementação conferida com o [exemplo oficial de shadow mapping da raylib 6.2](https://github.com/raysan5/raylib/blob/6.2/examples/shaders/shaders_shadowmap_rendering.c) e com o passe de sombras já existente na ilha. A iluminação da ilha original não foi migrada nem substituída.

**Verificação da entrega:** 500 verificações aprovadas em 21 grupos (370 sem GPU, 114 fluxos gráficos e 16 casos de renderização de materiais/iluminação). Incluem 12 novos casos de dados/integrações, quatro fluxos do inspetor e nove ensaios na GPU: sombra efetiva sobre o chão, alfa, luz pontual, níveis de qualidade, descarte de estado ao desligar, hierarquia, normais sob escala não uniforme e caster dinâmico. O cenário de custo usa 42 malhas, janela de 640×480 e quatro amostras por qualidade: a submissão pela CPU ficou entre aproximadamente 0,6 e 0,8 ms nesta máquina, sem medição isolada de GPU/VRAM/FPS. Capturas do editor inspecionadas em 1440×900 e 1100×700 e novo pacote exportado executado de outra pasta. Só o seletor nativo continua simulado nos testes de interface; não houve nova operação manual do Blender.

## T11 — Materiais e texturas editáveis

**Estado: Concluída**, aprovada pelo avanço para T12. Abra [Editor.exe](../Editor.exe), crie/abra um projeto e selecione um objeto com Modelo. Role **Propriedades** até a seção recolhível **Materiais**. Abaixo estão os recursos e limites da entrega original; a T12 acrescenta a iluminação descrita acima.

1. Escolha a **Parte do modelo**. Parte 0, Parte 1 etc. representam os materiais efetivamente usados pelas malhas do GLB; o material padrão sem uso que o carregador acrescenta não aparece como uma parte extra.
2. Use **Criar e atribuir material**, ou escolha um recurso existente em **Material da cena**. **Duplicar e atribuir** cria um recurso independente a partir da aparência efetiva da seleção. **Original do GLB** remove a atribuição daquela parte e recupera seu material importado.
3. Ajuste **Cor-base**, **Repetição da textura (U/V)**, **Rugosidade** e **Metalicidade**. Por padrão, essas alterações afetam somente o objeto selecionado. **Restaurar neste objeto** retira seu ajuste local e volta aos valores do recurso, mantendo a atribuição.
4. Para alterar todos os usuários do recurso, marque explicitamente **Editar recurso compartilhado**. Nesse modo também é possível renomear o material. A interface informa quantos usuários não têm ajustes próprios; um ajuste local continua tendo prioridade. A opção compartilhada volta ao padrão ao trocar objeto/parte/recurso. Objetos ocultos/bloqueados são protegidos também nas edições compartilhadas.
5. **Importar textura PNG** abre o seletor e copia a imagem para **Assets/Textures** do projeto. A cópia recebe nome baseado no SHA-256; importar conteúdo idêntico reutiliza o arquivo. A origem externa pode ser removida depois. **Remover textura** preserva cor e demais parâmetros. A biblioteca inclui filtro **Texturas** e informações do PNG; a atribuição é feita pelo inspetor.
6. Use **Desfazer/Refazer**, salve e reabra; confira também **Testar (F5)** e **Exportar jogo**. Gestos de edição geram uma ação no histórico. Cancelar o seletor ou rejeitar um PNG mantém a cena e o desenho anteriores. Importar cria um recurso do projeto: desfazer a atribuição não apaga essa cópia do disco.

### Persistência e reutilização

Os recursos de material pertencem ao documento da cena, com IDs estáveis; várias partes/objetos podem compartilhar um. Ainda não existe um arquivo independente de material nem uma biblioteca global entre cenas. Prefabs levam os materiais e as texturas usados pelo conjunto, permitindo reutilizá-los em outras cenas. Conflitos de IDs na importação são remapeados sem substituir materiais já existentes.

Salvar/Salvar como, cópias portáteis, recuperação e reimportação Blender preservam os ajustes. Atualizar um prefab conserva a lista local de atribuições/ajustes de material como um conjunto; restaurar a origem repõe os materiais do recurso. Editar um recurso compartilhado preserva a base anterior necessária à comparação do prefab. Publicar copia as texturas antes do JSON; como antes, desfazer a cena não desfaz uma publicação externa. A exportação inclui apenas os materiais usados, copia seus PNGs e dispensa os arquivos de prefab e as imagens de origem.

O editor lê **cenas v1–v5**. Documentos com materiais ou ajustes de material usam **v5**; sem esses dados, continuam usando v3/v4 conforme a presença de vínculos de prefab. Abrir cenas antigas não regrava seus arquivos. Editores anteriores não leem v5. O limite do JSON permanece **16 MiB**, incluindo bases de prefab; a recuperação precisa de margem para seus metadados.

### Renderização e limites desta entrega

- Textura-base externa: **PNG**, até **16 MiB**, de **1 a 4096 pixels por dimensão**. Cabeçalho e dimensões são conferidos antes da decodificação. Até **64 texturas externas carregadas**, com orçamento de **256 MiB descomprimidos**, por cena.
- Repetição UV entre **0,01 e 256**; rugosidade entre **0,04 e 1**; metalicidade entre **0 e 1**. Valores inválidos e partes inexistentes são rejeitados.
- Novas primitivas têm UV por face. Modelos antigos sem UV recebem projeção planar simples no shader, sem regravar o GLB; essa aproximação pode ter emendas. Para controle artístico, crie o mapeamento UV no Blender. UVs existentes são preservadas.
- Cor/PNG e parâmetros escalares afetam editor, teste e runtime pelo mesmo renderizador. Rugosidade e metalicidade controlam uma aproximação especular com a luz direcional atual. **Ainda não é PBR completo:** mapas normal/ORM, reflexos de ambiente e evolução de luzes/sombras não foram implementados nesta tarefa. Materiais originais sem atribuição editável mantêm o caminho anterior.
- Edição de um objeto/parte por vez, sem miniaturas/arraste de PNG, remoção de recursos pelo inspetor ou limpeza automática de arquivos sem uso. Esses incrementos podem ser priorizados depois, sem alterar a sequência por conta própria.

**Verificação:** 475 verificações passaram em 19 grupos, incluindo 17 novos casos sem GPU, sete novos fluxos da interface real e sete testes de pixels na GPU. Cobrem isolamento entre instâncias do mesmo GLB, restauração sem vazamento de estado, UV/repetição, efeito real de rugosidade/metalicidade, falhas atômicas, histórico, PNG portátil, recuperação, prefabs e exportação. Interface inspecionada em 1440×900 e 1100×700; executáveis publicados e pacote exportado executados de outra pasta. O seletor nativo continua substituído por respostas nos testes; não houve nova operação manual do Blender.

## Consolidação da Etapa B — versão 0.31.0

Os ajustes de T06/T10 foram aprovados em 18/11/2026 pelo pedido de iniciar a Etapa C/T11. A análise original e a resolução estão na [revisão da Etapa B](revisao-etapa-b.md#consolidação-executada--versão-0310). O estado atual está no [plano de tarefas](tarefas.md).

- **Salvar e renomear:** limite de **16 MiB por arquivo** compartilhado entre leitura e escrita de cenas. O tamanho inclui o JSON serializado e suas bases de prefab, não o tamanho dos GLBs. A verificação acontece antes de substituir arquivos. Renomear prepara, reabre e confere a cena antes de publicar; ao manter o mesmo caminho, usa a transação de Salvar. Falhas preservam originais, manifesto e edição pendente.
- **Recuperação:** uma edição que exceda o limite não substitui a cópia anterior. A cópia também tem limite de 16 MiB, incluindo seus metadados; perto do limite, mantenha margem. Reduza o conteúdo, desfaça a operação que fez a cena crescer ou distribua objetos entre cenas para salvar. A exportação inclui a cena inicial e as cenas conectadas por transições ativas, conforme a T20.
- **Prefabs grandes:** inserir/atualizar uma instância e preparar novos vínculos para publicação confere o tamanho antes de alterar a cena/origem. Outras edições ainda podem fazer o documento crescer; nesse caso, o salvamento/recuperação informa o limite e preserva os arquivos anteriores.
- **Pequenas rotações:** atualizar preserva ajustes locais de 0,01° e 0,1°, inclusive após salvar/reabrir. Um filho assim editado permanece local quando é removido na origem. Restaurar origem continua removendo ajustes explicitamente.
- **Inspetor:** clique nos cabeçalhos **Hierarquia**, **Prefab** e **Componentes** para recolher/expandir. Isso não altera o documento nem cria histórico; a organização dessas seções é da sessão.
- **Ajustes locais:** a seção Prefab informa quantos objetos foram ajustados, adicionados e excluídos, e quais propriedades diferem na seleção atual. Posição, rotação, escala e pai da raiz apenas posicionam a instância e não entram nessa contagem.
- **Origem:** **Conferir origem** consulta o arquivo e mostra se está na mesma revisão, mudou ou está ausente. A primeira consulta ocorre ao inspecionar um novo arquivo/revisão; depois use o botão para verificar alterações externas. A conferência não atualiza instâncias nem grava arquivos.
- **Comandos protegidos:** adicionar componentes na raiz vinculada e desagrupar um objeto pertencente a prefab ficam indisponíveis, com orientação ao passar o mouse. Edite os filhos ou desvincule primeiro. Atualizar/restaurar sem mudanças não marca a cena nem acrescenta uma ação de desfazer; a validação dos modelos continua sendo executada.

O resumo informa os ajustes, mas ainda não oferece restauração por propriedade, prévia de publicação, variantes, prefabs aninhados ou atualização coletiva. Publicar continua sendo uma gravação externa explícita; desfazer afeta somente a cena. Nenhum atalho foi alterado.

Abra [Editor.exe](../Editor.exe), na raiz do projeto. Ele abre a tela de projetos. Use **Novo projeto**, **Abrir projeto** ou escolha um recente. **Abrir demonstração** carrega a clareira de [clareira.blender.json](../assets/editor-demo/clareira.blender.json), exportada de [clareira.blend](../assets/editor-demo/clareira.blend). Não precisa compilar nem usar terminal para testar.

[Jogar.exe](../Jogar.exe) continua abrindo a ilha original. Editor e jogo são programas com funções diferentes, compartilhando a engine; não são duas versões do jogo.

## T01 — Painel Projeto e navegação pelos recursos

O painel **Projeto | Recursos**, na parte inferior, mostra o conteúdo do projeto inteiro. A lista **Recursos** à esquerda continua mostrando apenas os modelos usados pela cena atual. Abra/crie um projeto pelo menu **Projeto** para usar sua pasta como raiz da biblioteca. Em uma cena avulsa, a biblioteca fica limitada à pasta dessa cena e informa essa condição.

- **Duplo clique numa pasta**, ou **Abrir pasta**, entra nela; **Subir** volta um nível e **Raiz** retorna ao início do projeto.
- Sem busca, aparecem as entradas da pasta atual. **Buscar no projeto** procura nos caminhos de todas as subpastas, sem distinguir maiúsculas/minúsculas ASCII e letras acentuadas portuguesas. O texto acima da lista informa quando os resultados são globais.
- Os filtros **Todos**, **Cenas** e **Modelos** limitam os arquivos exibidos; pastas continuam disponíveis para navegar.
- Clique numa entrada para consultar tipo, caminho relativo e tamanho. O caminho completo aparece na dica do caminho/raiz. Cenas mostram nome interno, quantidade de objetos/recursos, erros de leitura e recursos ausentes.
- Em um GLB, **Verificar modelo** valida o carregamento estático e mostra suas dimensões em metros, ou o problema encontrado. Selecionar/verificar não insere objetos nem altera a cena.
- **Duplo clique numa cena**, ou **Abrir**, usa a mesma proteção de alterações pendentes: **Salvar e continuar**, **Descartar** ou **Cancelar**. O painel também reconhece cenas salvas com nomes JSON simples, além de `.scene.json` e `.blender.json`. Um manifesto de projeto pode ser aberto pelo painel e retoma sua cena inicial.
- **Atualizar** relê alterações feitas fora do editor. Salvar, renomear ou importar pelos controles existentes atualiza a biblioteca automaticamente.

A T01 cobre navegação e consulta. A T02 acrescenta a importação organizada descrita abaixo; a T03 permite arrastar recursos para posicioná-los na visão 3D. A importação pelo botão Abrir / Importar e pela janela continua disponível.

A biblioteca lista pastas, GLBs, JSONs e fontes `.blend`; JSONs de configuração são diferenciados de cenas quando possível. Não abre o Blender ao selecionar uma fonte. A varredura ignora entradas iniciadas por ponto e links simbólicos, tem limite de 20 mil entradas visitadas e profundidade de 32 pastas; um aviso indica listagem parcial. Não há monitoramento contínuo do disco nesta etapa. As divisórias redimensionáveis e as mensagens da biblioteca são descritas na T04 abaixo.

## T02 — Importação e identificação de recursos

1. Abra ou crie um projeto pelo menu **Projeto**. No painel **Projeto | Recursos**, clique em **Importar GLB** e escolha um modelo estático com texturas e buffers embutidos. O editor valida estrutura, malhas e carregamento antes de publicar a cópia.
2. O modelo aparece selecionado em **Assets/Models**, com um nome de arquivo que inclui uma assinatura. **Importar GLB** somente alimenta a biblioteca: não acrescenta objetos nem marca a cena como alterada. Cancelar o seletor preserva o estado atual.
3. Clique em **Adicionar a cena** nas informações do modelo. Cada clique cria um objeto selecionado, na origem X/Z e com a base em Y=0; mova-o com o manipulador ou pelo inspetor. O componente de colisão começa ausente e pode ser adicionado em Propriedades → Componentes. Cada inserção pode ser desfeita/refeita sem apagar o recurso da biblioteca.
4. Use **Salvar** para gravar os objetos da cena. Feche/reabra o projeto e selecione o GLB na biblioteca para inserir outras instâncias, inclusive em outra cena. O arquivo original escolhido na importação já não é necessário.

O identificador persistente é calculado com SHA-256 do conteúdo completo. Importar o mesmo conteúdo de outra pasta ou com outro nome reutiliza o registro, o arquivo e o ID. Modelos com nomes iguais e conteúdos diferentes ficam lado a lado; não substituem os anteriores. Importar uma versão alterada cria outro recurso: ainda não há atualização automática das instâncias antigas. O ID aparece abreviado nas informações; passe o mouse para consultá-lo por inteiro.

As cópias ficam em `Assets/Models/` e o registro em `.engine/asset-library.json`, com caminhos relativos ao projeto. Mantenha essas pastas junto do projeto ao movê-lo. O registro é gravado imediatamente, independentemente de salvar a cena. O painel oculta `.engine`; ela contém metadados do editor. A exportação inclui somente os modelos usados pela cena inicial e não depende desse registro. Cenas e modelos anteriores continuam legíveis. Ao salvar no editor atual, a cena passa para JSON v3; veja a migração na T09.

Se um arquivo registrado foi removido, importar novamente o mesmo conteúdo restaura o caminho e o ID. Um arquivo registrado que foi alterado no disco gera erro: o editor não o substitui silenciosamente. Falhas de validação/escrita preservam os recursos anteriores e são informadas na barra de estado. **Atualizar** relê mudanças externas; ainda não há limpeza automática ou exclusão de recursos pela biblioteca.

**Limites desta etapa:** GLB estático de até 64 MiB, com recursos embutidos; modelos com esqueleto e animações pertencem à T13. Não há conversão direta de FBX nem miniaturas. Para uma cena avulsa, **Importar GLB** e **Adicionar a cena** ficam desativados; use **Abrir / Importar** para manter o fluxo avulso anterior. Em um projeto, **Abrir / Importar** ou soltar um GLB na janela usa o novo registro e também insere um objeto. Um GLB colocado manualmente no projeto será registrado ao usar **Adicionar a cena**.

A exportação/reimportação de cenas pelo complemento Blender permanece separada. Objetos acrescentados localmente a uma cena Blender são preservados ao reimportá-la. Para arrastar modelos da biblioteca e escolher a posição na visão 3D, use o fluxo da T03 abaixo.

## T03 — Arrastar recursos para a cena

1. Abra um projeto e localize um GLB no painel **Projeto | Recursos**. Pode estar em uma pasta ou nos resultados da busca. Importe o modelo primeiro se ele ainda estiver fora do projeto.
2. Segure o **botão esquerdo** sobre a linha do modelo e arraste para a imagem da **Visão 3D**. Aparece uma prévia do próprio modelo com contorno verde, um marcador no contato e uma dica junto do cursor. A prévia não acrescenta objetos nem modifica o histórico ou a biblioteca.
3. Aponte para o chão ou outro objeto com **Colisão por caixa** ativada. Com caixas ajustadas ao modelo, o posicionamento consulta os triângulos da malha, inclusive com rotação/escala e com o modelo desativado. Com caixas manuais, consulta a caixa mundial usada na física. Se não houver apoio sob o cursor, usa o plano de construção **Y=0**. Funciona em perspectiva e nas vistas ortográficas.
4. **Solte o botão esquerdo** sobre um apoio válido para inserir. O objeto fica selecionado, com a base apoiada e o centro da base no contato; mantém orientação vertical e escala original. A instância começa sem componente de colisão, como no botão Adicionar a cena. Adicione-o pelo inspetor quando necessário.
5. **Esc**, perda de foco ou soltar fora da imagem cancela. Um cursor vermelho indica que não há apoio válido, por exemplo no céu, em paredes ou em tetos; soltar nesse ponto também cancela. Durante o arraste, a navegação da câmera e os comandos de edição ficam bloqueados para não alterar a posição de referência.
6. Cada inserção cria **uma ação de desfazer**. Ctrl+Z remove a instância; Ctrl+Shift+Z recupera o mesmo objeto e sua posição. Salve a cena para persistir as inserções; o pacote exportado conserva os recursos e posições da cena inicial.

O arraste usa os identificadores/reutilização da T02: três instâncias do mesmo modelo compartilham um recurso. Um GLB colocado manualmente dentro do projeto é registrado somente ao confirmar a inserção; cancelar não o copia para a biblioteca. Arquivos inválidos ou modificados durante o gesto geram mensagem na barra de estado e não alteram a cena.

**Limites do apoio:** modelos permanecem em pé, sem alinhar a rotação à inclinação. O contato é calculado no centro da base, sem verificar toda sua área; parte de um modelo largo pode ultrapassar a borda de um apoio pequeno. Objetos sem colisão não servem de apoio. O arraste usa posicionamento livre; os controles de encaixe continuam disponíveis nos manipuladores depois da inserção. A física do personagem continua usando as caixas existentes; a consulta de triângulos para posicionar objetos não implementa a colisão por malhas prevista na T14.

## T04 — Organização da interface e diagnóstico

### Ajustar e recuperar o espaço de trabalho

- Arraste a divisória entre **Cena** e **Visão 3D** para mudar a largura da coluna esquerda; entre a visão e **Propriedades** para mudar a coluna direita; e acima de **Projeto | Recursos** para ajustar a altura da área inferior. O cursor muda ao passar sobre cada divisória.
- Dentro da biblioteca, arraste a divisória entre a lista de arquivos e as informações do recurso. Ela também fica gravada nas preferências.
- O layout é salvo automaticamente ao soltar o mouse. Fechar e reabrir o editor recupera os tamanhos; escolher manualmente a aba Recursos/Mensagens também é lembrado. Isso não marca a cena como alterada nem cria ações no histórico de desfazer.
- Use **Interface → Restaurar layout padrão** para recuperar as dimensões iniciais e a aba Recursos. Cenas, recursos e edições ainda não salvas são preservados. Não precisa apagar arquivos de configuração manualmente.
- Ao diminuir a janela, o editor limita os painéis para manter a visão 3D utilizável. As preferências maiores não são substituídas só por redimensionar a janela. Controles da biblioteca e da barra de ferramentas quebram linha conforme o espaço; campos do inspetor se adaptam à largura e painéis com conteúdo maior permitem rolagem.

No Windows, as preferências ficam em `%LOCALAPPDATA%/FirstEngine/editor-layout.json`, fora dos projetos e do pacote exportado. Um arquivo corrompido ou de versão incompatível gera aviso e usa o padrão sem sobrescrevê-lo automaticamente. Um ajuste explícito ou Restaurar layout grava as novas preferências de forma atômica; falhas preservam a versão anterior. Testes automatizados usam preferências isoladas; o modo `--smoke-test` não lê nem grava as preferências pessoais.

A organização desta etapa mantém os painéis nas posições atuais e permite mudar seus tamanhos. Ainda não há painéis destacáveis, encaixe livre, múltiplas janelas ou vários perfis de layout. A janela continua abrindo no tamanho padrão; as preferências guardam as divisórias, não a posição da janela do Windows.

### Mensagens, erros e avisos

A área inferior oferece **Recursos** e **Mensagens**. O botão **Mensagens** da barra de estado também abre o histórico. O número na aba indica quantos registros de erro estão guardados. Erros de operações revelam o painel automaticamente e selecionam o diagnóstico; durante um arraste, a abertura é adiada até encerrar o gesto.

O histórico mostra **horário**, **tipo**, **operação** e **mensagem**. Selecione uma linha para consultar o contexto e o texto completo na área de detalhes, que pode ser rolada. **Copiar** copia o diagnóstico selecionado; **Limpar** retira somente o histórico de mensagens, preservando cenas, recursos e desfazer/refazer. Os filtros **Info**, **Avisos** e **Erros** combinam com a busca por texto ou contexto, sem distinguir maiúsculas/minúsculas ASCII.

Mensagens de importação, verificação de modelos, salvamento, exportação, reimportação e demais operações permanecem disponíveis depois que outra ação atualiza a barra de estado. Arquivo GLB ausente, grande demais ou com cabeçalho incompleto tem mensagens diferentes. Avisos de listagem parcial e recuperação do layout também entram no histórico.

O histórico contém os últimos 500 registros da sessão; repetições consecutivas do mesmo diagnóstico são agrupadas e contadas. Ele não é salvo entre execuções nem reúne integralmente os logs internos das bibliotecas. Os detalhes das operações do editor ficam acessíveis sem abrir o terminal.

### Foco e atalhos

Clique no painel que deseja controlar. **M/R/E**, enquadramento e vistas por teclado exigem foco na visão 3D e cursor sobre a imagem. **Ctrl+Z/Ctrl+Shift+Z** atuam sobre a cena quando o foco está em Cena, Visão 3D ou Propriedades. **Ctrl+S** e **F5** ficam disponíveis nos painéis de edição e Recursos, fora dos campos ativos; o painel Mensagens não executa atalhos da cena.

Durante edição de texto/números, diálogos ou gestos de arraste, os atalhos de edição da cena ficam bloqueados. Assim, digitar na busca, editar um nome ou usar Ctrl+Z num campo não desfaz objetos nem inicia o jogo. As divisórias ficam bloqueadas durante Testar e os arrastes de modelos/manipuladores. Nenhum novo atalho de teclado foi atribuído às opções de layout.

## T05 — Abertura e projetos recentes

A abertura sem argumentos mostra a tela inicial, sem carregar uma cena automaticamente.

- **Novo projeto:** no seletor do Windows, escolha o local e digite um nome, por exemplo `MinhaIlha.engine.json`. O editor cria a pasta `MinhaIlha/` nesse local, contendo `Projeto.engine.json`, `Scenes/Inicial.scene.json` e os recursos básicos. Não grava um manifesto solto no local selecionado nem substitui um projeto existente; escolha uma pasta nova ou vazia. O projeto já abre com um chão de 20 × 20 m.
- **Abrir projeto:** selecione seu arquivo `.engine.json`. O editor valida o manifesto, a cena inicial e seus modelos antes de substituir a edição atual. O arquivo não precisa estar na pasta do código da engine.
- **Projetos recentes:** os últimos 20 projetos abertos com sucesso aparecem em ordem de abertura, com título, caminho e data/hora local. Use **Buscar por nome ou caminho** e **Abrir**. A busca não diferencia maiúsculas/minúsculas ASCII e letras acentuadas portuguesas; aceita os filtros de texto do ImGui (termos separados por vírgula e exclusão com `-`).
- **Remover da lista:** retira somente a referência dos recentes. Preserva os arquivos, inclusive se aquele projeto estiver aberto. Abrir o projeto novamente o inclui na lista.
- Um arquivo movido, removido ou indisponível aparece com aviso. Você pode abrir seu novo endereço pelo botão **Abrir projeto** e retirar a referência antiga. Se a tentativa de abertura falhar, o diagnóstico aparece na tela e a edição anterior permanece disponível.
- **Abrir demonstração:** abre a clareira avulsa criada no Blender; ela não entra nos recentes de projetos.
- Durante a edição, use **Projeto → Início / Projetos recentes**. A cena continua em memória; **Voltar à edição** recupera o mesmo contexto. Criar/abrir outro projeto, abrir a demonstração ou sair protege alterações pendentes com **Salvar e continuar**, **Descartar** e **Cancelar**. Cancelar um seletor não troca a cena.

No Windows, a lista fica em `%LOCALAPPDATA%/FirstEngine/recent-projects.json`, separada do layout e dos projetos. Restaurar o layout não limpa os recentes. Caminhos são absolutos, deduplicados sem distinguir caixa no Windows; ao mover um projeto, abra seu novo endereço. Uma lista inválida gera aviso sem ser sobrescrita na leitura; uma abertura/remoção explícita bem-sucedida grava uma lista válida. Gravações usam arquivo temporário e substituição atômica. Cada abertura/remoção relê e mescla o registro sob uma trava curta; uma janela não apaga inclusões recentes de outra. Falhar ao gravar preferências não impede editar o projeto aberto; o aviso informa que ele não foi registrado.

A retomada abre a **cena inicial salva do projeto**. Não restaura automaticamente a última cena secundária, câmera/seleção ou alterações não salvas. As cópias de recuperação da T06 são oferecidas separadamente; abrir um recente não aplica uma cópia automaticamente. A lista não faz varredura do computador nem exclui pastas. O seletor nativo permanece o do Windows, com a instrução de criação no título.

Pela linha de comando, `--project arquivo.engine.json` e `--scene arquivo.scene.json` continuam abrindo diretamente; `--demo` abre a demonstração. `--smoke-test` sem caminho verifica a tela inicial e desativa tanto layout quanto recentes pessoais; `--demo --smoke-test` verifica a demonstração e `--play --smoke-test` verifica sua simulação. Falhas de abertura interativa permanecem na tela inicial com diagnóstico.

## T06 — Salvamento automático e recuperação

O editor grava uma **cópia da edição a cada 30 segundos**, enquanto houver alterações pendentes. Essa cópia fica separada do salvamento explícito: não substitui a cena, o manifesto do projeto, fontes Blender ou recursos. Não marca uma cena limpa como alterada nem acrescenta ações ao desfazer.

- A cópia contém objetos, transformações, colisões, ambiente, início do jogador, ajustes locais/reimportação, nome/destino da cena e configurações pendentes do projeto (título, versão e cena inicial). **Cenas novas ainda não salvas também entram na recuperação.**
- O intervalo é fixo nesta etapa. Durante edição de campos, arraste de controles/modelos, diálogos e simulação, a gravação aguarda um momento estável; o estado temporário do personagem no teste não é salvo. É preciso haver pelo menos uma cópia concluída para recuperar uma interrupção: alterações posteriores ao último intervalo podem se perder.
- **Interface → Criar cópia de recuperação agora** solicita a gravação sem esperar os 30 segundos. A barra de estado e Mensagens confirmam a operação ou mostram o erro. O comando fica disponível somente com uma edição pendente e recuperação habilitada.
- Ao abrir o editor, cópias disponíveis são oferecidas com **nome, projeto, destino e data/hora local**. **Projeto → Recuperar edições** ou o botão **Recuperar edições** da tela inicial permite consultar novamente. Cópias pertencentes a outro editor ainda aberto não aparecem; uma trava do sistema operacional é liberada mesmo após interrupção do processo.
- **Restaurar cópia** valida os dados e os modelos, abre a cena em memória e a deixa com alterações pendentes. Confira o resultado e use **Salvar** ou **Salvar como**. Nenhum arquivo original é alterado ao restaurar; a cópia continua protegida até salvar ou descartar explicitamente. Uma cena que nunca foi salva pede destino no primeiro Salvar. Se o arquivo de destino tiver desaparecido, também é solicitado um novo salvamento.
- **Agora não** e **Esc** fecham a oferta sem remover a cópia nem modificar a cena atual. Ela pode ser consultada novamente e volta a aparecer na próxima abertura. **Ignorar cópia** apaga somente aquela cópia de recuperação, mantendo os arquivos originais e as outras cópias; cópias corrompidas também podem ser ignoradas.
- Se a edição atual tiver alterações, restaurar outra cópia usa a proteção **Salvar e continuar / Descartar / Cancelar**. Falhar ao restaurar preserva a cena atual e a cópia; o diagnóstico permanece disponível. Cancelar o primeiro salvamento também preserva a recuperação.
- Salvar com sucesso, renomear um arquivo com gravação, descartar antes de uma troca bem-sucedida ou descartar ao sair remove a cópia pertencente àquela edição. Fechar normalmente continua pedindo para salvar/descartar alterações. Não são apagadas cópias de outras sessões.

No Windows, as cópias ficam em `%LOCALAPPDATA%/FirstEngine/Recovery/`, fora dos projetos e da exportação. Há um JSON atualizado atomicamente por sessão de edição, com arquivo temporário e trava. A cada intervalo, a cópia anterior daquela sessão é substituída somente após concluir a nova gravação. Uma falha mantém a última cópia válida e as alterações em memória, informa o erro e permite nova tentativa no próximo intervalo. Cópias inválidas não são sobrescritas ou removidas ao listar. O limite de cada JSON é 16 MB e a varredura avisa se ultrapassar 4096 entradas na pasta; não há exclusão automática por idade.

**Limites:** a recuperação guarda os dados editáveis e referências aos GLBs existentes; não duplica modelos/texturas nem faz backup completo da pasta do projeto. Mantenha esses recursos disponíveis. Não restaura a câmera do editor, seleção, histórico de desfazer ou posição temporária do jogador. As novas cópias guardam as revisões da cena e do manifesto; mudanças externas posteriores são detectadas ao tentar salvar. Cópias antigas continuam legíveis, mas exigem Salvar como em um arquivo novo por não informarem a revisão original. Gravação e leitura do JSON são síncronas; cenas maiores podem causar uma pausa breve. O intervalo e a política de retenção ainda não são configuráveis. Isso não cria saves de progresso dos jogos exportados.

Testes e `--smoke-test` usam preferências isoladas/desabilitadas, incluindo recuperação; não consultam ou apagam cópias pessoais.

## Salvamento seguro e conflitos

- **Destinos:** Salvar/Salvar como aceitam cenas JSON compatíveis. Catálogos internos, manifesto, fonte Blender, modelos e cópias de recuperação são protegidos. Num projeto, escolha `Scenes/` ou outra pasta de cenas dentro dele; `Assets/` e `.engine/` são reservadas. Um JSON de configuração existente também é recusado. Equivalência de caminhos considera maiúsculas/minúsculas e aliases de arquivos no Windows.
- **Falhas de gravação:** cena, recursos portáteis e configurações são preparados antes da publicação. As versões anteriores são mantidas até concluir; uma falha de substituição restaura o que já foi publicado. Falhar não limpa a cópia de recuperação nem marca a edição como salva. Se a própria restauração falhar, o diagnóstico informa onde ficaram os arquivos anteriores.
- **Outra janela/alteração externa:** cada abertura e gravação registra a revisão do arquivo. Uma trava curta serializa operações de escrita do editor; antes de publicar, ele confere as revisões. Você pode abrir o mesmo projeto em mais de uma janela, mas uma versão obsoleta não substitui silenciosamente a mais recente. A trava dura a operação, não toda a sessão.
- **Conflito somente na cena:** confira a versão do disco ou use **Salvar como** em um arquivo novo. A nova cena passa a ser a edição ativa, e a original permanece intacta. Isso não altera automaticamente a cena inicial.
- **Conflito no manifesto:** use **Salvar como** em um arquivo novo dentro do projeto para resgatar uma **cópia independente da cena**. O editor informa o caminho; mantém a edição atual, suas configurações pendentes e a recuperação, porque o manifesto mudou. Confira as versões antes de reabrir o projeto ou descartar essas configurações. Essa cópia não conclui automaticamente “Salvar e continuar”. Cópias antigas sem revisão seguem essa mesma regra.
- **Trocas canceladas ou malsucedidas:** cena, título/versão pendentes e recuperação ficam como estavam. O descarte só é efetivado com a abertura/criação bem-sucedida do destino ou a saída explícita.

O mecanismo reverte falhas de escrita detectadas durante a operação; ainda não existe um diário transacional que reconcilie automaticamente uma queda de energia entre a publicação do manifesto e da cena. Uma interrupção nesse intervalo pode deixar arquivos ocultos `.editor-backup-*` junto aos originais. As cópias automáticas continuam separadas e não substituem um backup completo do projeto.

## T07 — Seleção múltipla e controle dos objetos

- **Clique simples** na lista ou na visão 3D substitui a seleção. **Ctrl+clique** adiciona ou retira objetos. Na visão 3D, Shift+clique também alterna objetos; **Shift+clique na lista** seleciona um intervalo a partir do último clique simples/Ctrl. Ctrl+Shift soma o intervalo à seleção atual. Clique no vazio da visão limpa a seleção; com Ctrl/Shift, preserva-a.
- **Ctrl+A**, com foco na lista ou na visão, seleciona todos os objetos visíveis e desbloqueados. A lista tem rolagem própria e indica quantos estão selecionados. O último selecionado é o ativo: contorno laranja, demais membros em amarelo. Grupos permanentes e pais/filhos são descritos na T08 abaixo.
- **M/R/E** mantêm mover/girar/escala. Com vários objetos, o pivô fica no centro dos limites mundiais do conjunto. Mover mantém os deslocamentos relativos; girar move e orienta os objetos ao redor desse centro. **Local** orienta o manipulador pela rotação do último selecionado; os campos relativos do inspetor usam os eixos do mundo.
- **Escala de vários objetos é uniforme**, por qualquer alça: amplia/reduz também as distâncias ao centro, preservando as proporções e evitando cisalhamento. Um objeto continua aceitando escala por eixo. No inspetor do conjunto, digite deslocamento em metros, rotação em graus ou fator de escala e confirme no respectivo **Aplicar**; as entradas são relativas ao estado atual, e zeradas após aplicar.
- Um arraste completo produz **uma ação de desfazer** para todos. **Esc** ou perder o foco da aplicação cancela o gesto e restaura o conjunto. **Alinhar grade** move o centro com um deslocamento comum; **Apoiar/End** desce o conjunto até o primeiro contato por caixas, mantendo as distâncias entre os objetos. Esse apoio não resolve interpenetração existente nem substitui colisão por malhas.
- **Duplicar/Ctrl+D** cria cópias locais com IDs novos, compartilhando os recursos e deslocando o conjunto em +1 m no X mundial. **Excluir/Delete** remove todos os selecionados com uma ação de desfazer. Objetos importados excluídos são registrados para não reaparecerem na reimportação.
- **Ocultar/H** retira os objetos somente da visualização/apoio/seleção por clique do editor. **Mostrar** restaura os selecionados; **Mostrar todos/Alt+H** restaura a visibilidade de todos. A lista continua exibindo os ocultos, marcados como `[oculto]`, para que possam ser encontrados.
- **Bloquear** impede transformações, apoio, duplicação e exclusão pelos controles do editor. Objetos bloqueados continuam visíveis e servindo de apoio, mas não são escolhidos por clique na visão. Selecione-os pela lista para consultar ou usar **Desbloquear**; há também **Desbloquear todos**. Uma seleção que contenha qualquer oculto/bloqueado exige mostrar/desbloquear antes de editar a geometria, sem aplicar uma alteração parcial ao restante.

**Ocultar e bloquear são estados de autoria.** São salvos na cena e na recuperação, aceitam desfazer/refazer e acompanham os IDs na reimportação. **Testar e o jogo exportado mantêm a presença e colisão de todos os objetos**, inclusive os ocultos na edição. Isso não é um controle de ativação ou remoção do jogo. A reimportação explícita mantém as regras dos ajustes locais documentadas abaixo; o bloqueio não congela alterações no GLB de origem.

Os novos atalhos de objetos atuam somente com foco em Cena/Visão 3D, fora de campos, diálogos, gestos e Testar. Atalhos de câmera e texto continuam disponíveis em seus contextos anteriores. A seleção atual é temporária e não é restaurada ao abrir a cena; os estados oculto/bloqueado persistem.

## T08 — Hierarquia e parentesco

A lista **Objetos** agora mostra uma árvore. Uma relação pai/filho faz o filho acompanhar a transformação do pai. Por exemplo, sem rotação/escala, um pai em X=10 e um filho em X local=2 colocam o filho em X mundial=12; mover o pai para X=20 leva o filho para X mundial=22. A posição local do filho permanece 2.

1. Crie dois ou mais blocos e selecione-os por Ctrl+clique. Em **Propriedades → Hierarquia**, use **Agrupar seleção**. O editor cria um objeto `[Grupo]`, sem malha/colisão, no centro dos limites; os objetos viram filhos sem mudar sua aparência ou posição mundial. Se todos tinham o mesmo pai, o grupo mantém esse pai; caso contrário, nasce na raiz.
2. Selecione o grupo na árvore e use **M/R/E**, ou os campos de transformação. Os filhos acompanham a translação, rotação e escala. Selecionar pai e filho juntos aplica a operação à raiz somente uma vez. Um gesto continua gerando uma ação de desfazer para toda a subárvore.
3. A seta junto ao pai recolhe/expande seus filhos; clicar no nome seleciona. O intervalo de Shift segue as linhas visíveis, sem incluir os filhos de um ramo recolhido. A expansão e a seleção são temporárias e não marcam a cena como alterada.
4. **+ Grupo**, no painel Cena, cria um grupo vazio na origem mundial. Renomeie-o em **Nome**, nas Propriedades, e acrescente filhos pelo controle de pai. Qualquer objeto pode ser pai, inclusive um objeto com malha; grupos são apenas nós de organização sem desenho/colisão próprios.
5. Para trocar o pai, selecione o objeto/conjunto, escolha **Pai / novo destino** e use **Aplicar pai**. Com **Manter transformação mundial** marcado, posição, rotação, escala e aparência mundial são preservadas; os valores locais são recalculados. Desmarcado, os valores locais são mantidos e o resultado mundial passa a seguir o novo pai. **(Sem pai)** retira a relação. O seletor impede ciclos e destinos ocultos/bloqueados; a engine valida novamente antes de aplicar.
6. **Desagrupar**, com um grupo selecionado, remove somente esse nó e liga seus filhos ao pai anterior do grupo, preservando o resultado mundial. **Excluir**, ao contrário, remove a subárvore inteira. Duplicar também copia toda a subárvore, com IDs novos e relações internas remapeadas; o deslocamento de +1 m no X mundial é aplicado uma vez nas raízes. Essas operações aceitam desfazer/refazer.

Na seleção individual, **Coordenadas mundiais** alterna os campos entre o resultado final e a transformação relativa ao pai. Desmarcado é o modo **Local**, padrão. Essa opção é independente de **Local** na barra do manipulador, que escolhe a orientação das alças. Câmera, enquadramento, apoio, seleção por clique, desenho e colisão consideram as matrizes mundiais. As colisões continuam sendo caixas alinhadas ao mundo; parentesco não transforma essas caixas em colisão por triângulos.

**Proteções herdadas:** ocultar ou bloquear um pai se aplica aos descendentes na edição. Um filho com bloqueio/ocultação próprios também impede transformar, reagrupar, duplicar ou excluir a subárvore através do pai. Selecione os nós pela lista para mostrar/desbloquear; estados herdados precisam ser retirados no ancestral ou pelos comandos globais. O teste e o jogo exportado continuam usando todos os objetos e suas colisões. Os grupos não aparecem como geometria no jogo.

**Escala e formas:** a engine calcula a composição exata das matrizes, inclusive quando escala não uniforme e rotação nos ancestrais produzem cisalhamento. Desenho, raios e colisões usam essa mesma composição. Entretanto, uma troca de pai ou edição mundial pode exigir um cisalhamento que não cabe em posição/rotação/escala locais; nesse caso, a operação é recusada integralmente, com orientação para usar escala uniforme no pai ou editar no modo Local. A interface não aproxima a transformação silenciosamente. Desagrupar também pode ser recusado por esse motivo, preservando o grupo. Escala coletiva da T07 continua uniforme.

**Persistência e Blender:** cenas planas e hierárquicas antigas permanecem legíveis. A T08 introduziu JSON v2 para pais/grupos; com a T09, o editor salva cenas sem vínculos de prefab em **JSON v3** e cenas vinculadas em **v4**, mantendo transformações locais e IDs de pais. Editores/runtimes antigos não abrem v3: use os executáveis atualizados e preserve uma cópia para voltar ao formato anterior. A exportação inclui a árvore e usa o runtime atual. Cópias de recuperação guardam os mesmos dados. Reimportar preserva os ajustes locais de parentesco e os grupos criados no editor; se um pai da origem desaparecer mas ainda for necessário para filhos locais, ele é mantido como um grupo vazio chamado **Pai preservado**, evitando deslocá-los. O complemento Blender continua exportando seu formato plano; esta etapa não importa automaticamente a hierarquia do Blender.

A hierarquia aceita até 128 níveis e os limites existentes da cena. Pais ausentes, ciclos e composições numericamente inválidas são recusados. Esta etapa organiza transformações; o sistema de componentes é a T09.

## T09 — Objetos com componentes configuráveis

Selecione **um objeto** na árvore ou na visão 3D e role **Propriedades** até **Componentes**. A seleção múltipla continua oferecendo as operações coletivas da T07; a edição de componentes é individual nesta entrega.

| Componente | Presença e propriedades | Efeito no jogo |
|---|---|---|
| Transformação | Obrigatório; posição, rotação e escala, locais/mundiais como na T08. | Define a transformação do objeto e dos filhos. |
| Modelo | Opcional; recurso GLB estático e **Modelo ativo**. | Desativar retira o desenho, preservando o recurso e a colisão. |
| Colisão por caixa | Opcional; **Colisão ativa**, **Ajustar ao modelo**, centro e dimensões locais em metros. | Somente caixas ativas bloqueiam o personagem e servem de apoio. |

### Adicionar, configurar e remover

1. Crie um bloco ou use **+ Grupo** para começar com um objeto vazio. Em **Adicionar componente**, escolha **Modelo** ou **Colisão por caixa**. O catálogo desabilita partes já presentes; Transformação é obrigatória e não pode ser removida.
2. **Modelo** usa inicialmente o primeiro recurso da cena; escolha outro em **Recurso da cena**. O caminho completo aparece na dica. Se não houver recursos, adicione uma primitiva ou insira um GLB da biblioteca antes. O seletor usa os modelos já registrados na cena, não toda a biblioteca do projeto.
3. Com um modelo, uma nova caixa começa com **Ajustar ao modelo** ligado: os limites locais acompanham o GLB escolhido. Desmarcar copia os limites atuais para os campos **Centro local (m)** e **Dimensões locais (m)**, que passam a ser editáveis. Num objeto sem modelo, a caixa começa manual, centralizada e com 1×1×1 m.
4. Ajuste os valores arrastando os campos; **Ctrl+clique** permite digitar. Dimensões devem ser positivas, a partir de 0,001 m. Escala e rotação do objeto e dos pais são aplicadas depois; os campos não são dimensões mundiais.
5. Marque **Visualizar colisões** para conferir os volumes azuis na edição. **Modelo ativo** e **Colisão ativa** são independentes: é possível criar decoração sem colisão, um volume de colisão sem modelo, ou manter uma malha desativada com colisão ativa.
6. Use **Remover Modelo** ou **Remover Colisão**. Uma caixa ajustada depende do modelo, mesmo desativada: antes de remover a malha, desmarque Ajustar ao modelo ou remova a caixa. Uma tentativa incompatível mostra o motivo em Mensagens e preserva o objeto e o histórico.
7. Remover a última parte opcional deixa um grupo vazio com o mesmo ID, nome, transformação e filhos. Adicionar componentes a um grupo o converte em objeto comum; ele continua podendo ser pai. **Desagrupar** se aplica a grupos vazios, para preservar componentes de objetos comuns.

Adicionar/remover, trocar recursos, ativar/desativar e editar valores aceitam **Desfazer/Refazer**. Um arraste numérico forma um gesto de histórico. Objetos ocultos/bloqueados, ancestrais protegidos ou descendentes protegidos impedem a edição conforme as regras da T07/T08. Duplicação copia as propriedades de cada instância; os recursos continuam compartilhados.

**Modelo ativo** afeta editor e jogo. **Ocultar** continua sendo uma preferência de autoria e não retira objetos do runtime. Visualizar colisões é apenas uma ajuda visual temporária; ela não altera o arquivo da cena. Componentes desativados conservam suas propriedades, dependências e recursos no pacote exportado.

### Persistência, migração e teste

O editor lê cenas **v1–v7**; a T13 usa v7 com personagem, a T12 usa v6 com luzes e a T11 usa v5 quando há apenas materiais. Sem esses dados, continuam válidas as regras abaixo: a T09 introduziu os componentes v3 e a T10 acrescenta vínculos de prefab v4. Cenas v1/v2 são convertidas em memória: posição/rotação/escala tornam-se o componente obrigatório; recursos existentes tornam-se Modelo ativo; `collision: true` torna-se uma caixa ativa ajustada ao modelo. Pais, grupos, IDs, proteções e ajustes locais permanecem. Abrir não regrava o original. **Salvar/Salvar como** grava **JSON v3** para cenas sem vínculo de prefab, inclusive para cenas planas; cenas vinculadas usam v4 como descrito na T10; preserve uma cópia se precisar voltar a um editor antigo, que não lê esse formato.

No JSON v3, cada objeto guarda `components.transform` e, quando presentes, `components.model` e `components.box_collider`. Transformação não tem duplicata nos campos antigos. A caixa guarda `enabled`, `fit_model`, `center` e `size`; o modelo guarda `asset` e `enabled`. Tipos futuros desconhecidos, dependências inválidas e versões incompatíveis recusam abertura, evitando um salvamento que descarte componentes silenciosamente. Identidade, parentesco e metadados de autoria continuam separados desses componentes. O catálogo inicial é fechado e extensível em código; não há um sistema de scripts ou ECS dinâmico nesta tarefa.

Salvamento transacional, recuperação e exportação usam o mesmo formato. A reimportação Blender continua aceitando o exportador v1: ajustes locais de componente, ativação e remoções são preservados pelos IDs/overrides. Sem ajuste local, os campos continuam seguindo a origem. Transformação e parentesco conservam as regras da T08. O complemento Blender continua exportando cenas planas e não escreve as novas caixas manuais.

**Testar (F5)** cria uma sessão temporária com uma cópia dos volumes físicos. Posição, velocidade e animação do jogador ficam na sessão; o documento editável não é atualizado pelo movimento. Componentes ficam bloqueados durante o teste. Parar e salvar conserva os dados de autoria. O pacote exportado usa as mesmas regras de componentes e colisão.

**Limites:** até um Modelo e uma Colisão por caixa por objeto; sem edição coletiva de componentes. A física permanece por caixas alinhadas ao mundo: rotações aumentam a aproximação, inclusive nos volumes manuais. Caixas orientadas, cápsulas, superfícies reais, corpos dinâmicos e comportamentos pertencem às tarefas seguintes. Uma caixa desativada não serve de apoio ao arraste; uma caixa manual ativa pode servir mesmo sem malha. Nós sem qualquer volume ativo continuam acessíveis pela árvore.


## T10 — Modelos reutilizáveis de objetos (prefabs)

Um **prefab** é um recurso do projeto que guarda um objeto/conjunto, seus filhos, modelos e colisões. Cada instância tem IDs próprios e conserva uma base de comparação com a origem. Assim, é possível reutilizar um conjunto de pedras, modificar uma cópia localmente e escolher quando receber as mudanças da origem. Não há atualização automática ao abrir a cena.

### Criar e instanciar

1. Abra um projeto, monte os objetos/componentes e selecione o conjunto. Pais selecionados incluem seus descendentes. Objetos ocultos/bloqueados e subárvores protegidas devem ser liberados antes.
2. Em **Propriedades → Prefab**, preencha **Nome do novo recurso** e clique em **Salvar seleção como prefab**. O editor cria uma pasta exclusiva em `Assets/Prefabs`, com o arquivo legível `.prefab.json` e cópias dos GLBs necessários. Nomes iguais não sobrescrevem outro recurso.
3. Criar o recurso não modifica a cena, não vincula os objetos originais e não cria histórico de edição. O arquivo é gravado imediatamente, como a importação de recursos. A biblioteca navega até o recurso recém-criado.
4. Use **Instanciar prefab** nas informações da biblioteca ou dê **duplo clique** no arquivo. O filtro **Prefabs** ajuda a encontrá-lo. A inserção cria uma raiz **[Prefab]** na origem; o pivô fica no centro horizontal e na base dos limites do conjunto, de modo que Y=0 apoie sua base no chão. As distâncias, rotações, escalas e componentes dos filhos são preservados.
5. Mova/gire/redimensione a raiz para posicionar a instância. Crie outras cópias pela biblioteca ou duplique a raiz inteira. Cada inserção/duplicação tem histórico; desfazer uma inserção não apaga o recurso da biblioteca. Os GLBs podem ser compartilhados entre instâncias.

A criação normaliza uma raiz de grupo com transformação identidade na origem do recurso. Transformações compostas com cisalhamento que não cabem em um TRS local são recusadas sem deformar o conjunto: selecione também o pai responsável ou use escala uniforme. Flags de ocultação/bloqueio de autoria não são transferidas para o recurso novo; estado ativo de Modelo/Colisão é preservado. Instâncias são inseridas pelo botão/duplo clique; esta entrega não acrescenta arraste de prefabs.

### Editar a origem e escolher a atualização

Selecione a raiz ou um filho da instância. O bloco **Prefab** mostra o arquivo de origem e oferece **Selecionar raiz do prefab**. Edite os filhos pelo inspetor/manipuladores habituais e escolha:

| Comando | Resultado |
|---|---|
| **Publicar na origem** | Salva a subárvore atual no recurso, preservando os IDs de origem dos nós conhecidos e incluindo os novos. A transformação de posicionamento da raiz fica fora do recurso. |
| **Atualizar instância** | Lê a origem e aplica mudanças onde não há ajuste local, preservando as personalizações daquela instância. |
| **Restaurar origem** | Repõe objetos/propriedades da origem, recria exclusões locais e retira adições locais. Conserva pai, posição, rotação e escala da raiz. Aceita desfazer. |
| **Desvincular prefab** | Retira somente o vínculo. Objetos, filhos, transformações e recursos continuam na cena e o arquivo do prefab permanece na biblioteca. Aceita desfazer. |

**Publicar na origem grava um recurso externo à cena. Desfazer/refazer afeta a cena e seus vínculos, sem regravar esse arquivo.** O comando verifica a revisão lida anteriormente e usa uma trava de publicação separada do arquivo. Uma origem alterada por outra edição gera conflito e permanece intacta; primeiro confira/atualize a instância ou crie um novo prefab. Recursos são preparados e validados em uma pasta própria antes de substituir o JSON da origem. Versões anteriores dos GLBs são mantidas, pois instâncias e cenas ainda podem referenciá-las; não há coleta automática de arquivos não utilizados nesta etapa.

Atualizar uma instância não altera as outras. Depois de publicar, selecione cada cópia desejada e use Atualizar instância ou Restaurar origem. Arquivos carregados e cópias de recuperação guardam a base usada na última atualização, permitindo comparar valores mesmo após fechar o editor.

### Regras dos ajustes locais

- A comparação usa os valores atuais e a última base recebida. Nome, posição, rotação, escala, ocultação e bloqueio são comparados separadamente. Posição, rotação e escala são locais; cada vetor/quaternion é uma propriedade inteira. Retornar um valor à base permite que ele siga novamente a origem.
- Modelo (presença/recurso/ativação) e Colisão (presença/ativação/ajuste/centro/dimensões) são mesclados por componente completo. Uma edição local nesse componente conserva sua configuração inteira. Uma combinação incompatível com as dependências da T09 é recusada, mantendo a cena anterior.
- Mudanças locais de pai dentro da instância são conservadas. Tirar um nó vinculado para fora ou aninhar instâncias exige **Desvincular prefab** primeiro. Grupos internos comuns são permitidos. Desagrupar nós vinculados também exige desvinculação; excluir uma raiz remove toda a instância e seu vínculo.
- Objetos apagados localmente não reaparecem ao Atualizar instância; Restaurar origem os recria com seus IDs de instância. Objetos novos na origem são incorporados. Adições locais sobrevivem à atualização e saem na restauração.
- Um nó retirado da origem é removido se permaneceu sem ajustes; se foi editado, fica como objeto local. Um pai ainda necessário para uma adição/um parentesco local é preservado como grupo vazio. A restauração completa remove esses excedentes.
- Duplicar a raiz inteira copia o vínculo e gera IDs novos. Uma cópia parcial é um objeto local comum: se permanecer dentro da instância, é uma adição local; pode sair dela sem carregar um vínculo próprio.
- A raiz vinculada permanece um grupo de posicionamento. Acrescente modelos/colisões nos filhos ou desvincule para converter a raiz em objeto comum. Proteções de ancestrais/descendentes continuam impedindo mudanças parciais acidentais; o modo Testar bloqueia os comandos.

### Arquivos, recuperação e distribuição

O recurso usa o mesmo esquema de componentes da cena, com `type: first-engine-prefab` e `prefab_id` estável. Cenas com vínculos são gravadas em **JSON v4**: guardam caminhos relativos, ID do recurso, revisão e correspondência entre IDs da origem/instância, com os valores-base por nó. Cenas sem vínculos continuam sendo gravadas em v3. Com materiais, cenas e prefabs usam v5; com luzes usam v6. O editor atual lê cenas v1–v9. Editores anteriores não leem formatos posteriores aos seus. Prefabs são recursos, não cenas jogáveis: a biblioteca instancia o arquivo e a abertura nativa como cena é recusada.

Salvar e recuperar conservam os vínculos e ajustes. Mover o projeto inteiro conserva caminhos relativos; leve também as pastas completas dos recursos. Se a origem desaparecer, os objetos já expandidos continuam carregando, testando e exportando; atualizar/publicar exige uma origem válida, e Desvincular permite continuar editando independentemente. Esta etapa não procura automaticamente arquivos renomeados/movidos nem oferece variantes ou vínculos aninhados.

A exportação expande todas as instâncias em objetos normais, copia os GLBs usados e retira metadados de autoria dos prefabs. O pacote final não precisa dos arquivos `.prefab.json`, de revisões antigas de GLBs ou do editor para rodar. Renderização, raios e caixas continuam usando componentes e matrizes da T08/T09. A origem Blender não controla as instâncias locais acrescentadas no editor; reimportar preserva esses objetos e seus vínculos.


## Mover, girar e redimensionar na visão 3D

Selecione um objeto na lista ou clicando na visão 3D. A barra acima da imagem oferece:

| Ferramenta | Atalho | Controle |
|---|---|---|
| Mover | M | Arraste as setas X/vermelho, Y/verde, Z/azul; os pequenos quadrados movem em um plano e o centro acompanha o plano da câmera. |
| Girar | R | Arraste um anel; o anel externo gira em relação à câmera. |
| Escala | E | Arraste um eixo para mudar uma dimensão ou o centro para mudar todas proporcionalmente. A escala permanece positiva. |

Os atalhos M/R/E funcionam com foco na visão 3D e cursor sobre a imagem, sem um campo de texto ou diálogo ativo. Atalhos com Ctrl/Alt não trocam ferramentas. Em Testar, os controles continuam sendo os do personagem.

**Local** orienta os eixos conforme a rotação do objeto; desmarcado, usa os eixos do mundo. A escala sempre utiliza os eixos locais para evitar cisalhamento da malha. Os campos numéricos do inspetor permanecem disponíveis.

### Navegação como no Blender

| Controle | Ação |
|---|---|
| Botão do meio + arrastar | Orbitar ao redor do ponto de interesse, com limite vertical para evitar inversão. |
| Shift + botão do meio + arrastar | Deslocar câmera e ponto de interesse no plano da visão. |
| Scroll | Aproximar/afastar proporcionalmente à distância; na ortográfica, ajustar a área visível. |
| Ctrl + botão do meio + arrastar verticalmente | Zoom contínuo: para cima aproxima, para baixo afasta. |
| F ou ponto do teclado numérico | Enquadrar o objeto selecionado e definir seu centro como ponto de órbita, preservando o ângulo. |
| Home | Enquadrar todos os objetos; em cena vazia, enquadrar o início do jogador. |
| Num 1 / 3 / 7 | Frente / direita / topo, em projeção ortográfica. |
| Ctrl + Num 1 / 3 / 7 | Trás / esquerda / base. |
| Num 5 | Alternar perspectiva/ortográfica preservando o tamanho aparente no centro. |

O menu **Visão**, acima da imagem, oferece enquadramento, as seis vistas e a troca de projeção também para quem não tem teclado numérico. As vistas respeitam o eixo vertical Y da engine, sem converter as coordenadas da cena para o Z vertical do Blender. A seleção por clique e os manipuladores usam a projeção da câmera nas duas modalidades.

A navegação começa somente na imagem 3D, com a janela em foco e sem campos/diálogos ativos. Um arrasto iniciado na imagem continua ao cruzar sua borda e termina ao soltar o botão; perder o foco, abrir um diálogo ou iniciar uma seleção cancela a captura. O botão precisa ser pressionado novamente para iniciar outro gesto. A câmera fica parada durante a manipulação de objetos. WASD, Ctrl/Espaço e botão direito não movimentam mais a câmera na edição. A posição da câmera de edição não altera a cena, o histórico ou a câmera do personagem.

**Ctrl+S**, **Ctrl+Shift+S**, **Ctrl+Z** e **Ctrl+Shift+Z** continuam salvando/salvando como/desfazendo/refazendo. Ctrl só aciona o encaixe durante um arrasto de objeto; com o botão do meio, aciona o zoom.

Ative **Encaixe** ou segure **Ctrl** durante um arrasto. Ajuste o incremento ao lado da opção: movimento começa em **0,25 m**, rotação em **15°** e escala em **0,1 do fator relativo ao início do arrasto**. O encaixe trabalha a partir do início do gesto; **Alinhar grade** arredonda a posição absoluta X/Y/Z à grade mundial, usando o passo de movimento, inclusive quando outra ferramenta está selecionada. Isso não altera rotação ou escala.

**Apoiar (End)** desce a base transformada do objeto até a superfície com colisão mais alta abaixo dele, com sobreposição na projeção X/Z. Exclui o próprio objeto, decoração sem colisão e superfícies acima da base. Se não houver apoio real abaixo, usa o plano virtual Y=0 do editor quando o objeto estiver acima dele. Um objeto já dentro do chão precisa ser levantado antes. O comando preserva X/Z, rotação e escala. Como a física atual, usa caixas alinhadas ao mundo; não acompanha triângulos, inclinações de malhas ou terrenos esculpidos.

Um arrasto inteiro gera **uma única ação de desfazer**. **Esc** durante o arrasto cancela e restaura o estado anterior; perder o foco também cancela. Enquanto arrasta, câmera, seleção e demais comandos de edição ficam bloqueados para manter a operação estável. Ctrl+Z desfaz e Ctrl+Shift+Z refaz depois de soltar o mouse. Cancelar ou voltar exatamente ao início não cria histórico nem mantém uma marca de ajuste local. Alterações concluídas são salvas e preservadas nas próximas reimportações do Blender.

## Criar seu projeto e gerar um jogo

1. Clique em **Projeto → Novo projeto**. No diálogo, escolha onde criar e digite um nome, por exemplo `MinhaExploracao.engine.json`. O editor cria uma **subpasta MinhaExploracao**, com manifesto de projeto, cena inicial e recursos; não substitui uma pasta existente com conteúdo.
2. O projeto começa com um chão de 20 × 20 m. Use **+ Bloco** e **+ Chão**; ambos já possuem colisão. Selecione e ajuste posição, rotação e escala nas propriedades. Os blocos servem para construção/testes; você pode substituí-los por modelos curvos do Blender.
3. O campo **Nome da cena** no inspetor altera o nome exibido e gravado dentro do documento; **Arquivo** mostra o caminho salvo ou informa que a cena ainda não foi salva. **Salvar** ou Ctrl+S grava a cena e as configurações do projeto; na primeira gravação de uma cena nova, abre o seletor de destino. Cancelar mantém a cena aberta e ainda não salva. **Salvar como** cria uma cópia em outro arquivo e copia os GLBs para acompanhá-la, preservando o arquivo anterior; em um projeto, o destino precisa ficar dentro da pasta dele.
4. **Nova cena** pede um nome e cria outro chão ao confirmar. O nome vira a sugestão de arquivo, como `Floresta.scene.json`, sem código aleatório. Nome vazio, inválido ou já utilizado nessa pasta é recusado; Cancelar não troca a cena aberta. Salve as cenas dentro de `Scenes/`; o seletor **Cenas** à esquerda permite alternar entre os JSONs dessa pasta e indica quando a cena atual não foi salva. **Abrir / Importar** também abre cenas e importa recursos externos. Ao salvar uma cena importada em um projeto, os recursos externos são copiados para ele.
5. No menu **Projeto**, configure **Nome do jogo**, **Versão** e **Usar esta cena como inicial**. Nome e versão são gravados com Salvar; definir a cena inicial salva imediatamente. Ao reabrir o projeto, a cena inicial aparece.
6. **Testar/F5** executa a cena atual. **Esc** encerra o teste; o movimento temporário não modifica os dados da edição.
7. Use **Projeto → Abrir projeto** e selecione o manifesto `Projeto.engine.json` para retomar um projeto existente, inclusive depois de fechar o editor.
8. Clique em **Exportar jogo → Gerar pasta jogável**. A cena atual é salva, mas o pacote utiliza a **cena inicial do projeto**, indicada no diálogo. Digite o nome de uma **nova pasta de destino** no seletor. O editor valida os modelos e gera o pacote; uma versão anterior nunca é sobrescrita.
9. Abra o executável gerado. Você pode copiar a pasta inteira para outro local ou outra máquina Windows compatível; mantenha executável, manifesto, dados e licenças juntos.

**Projeto**, **cena** e **save de partida** têm funções diferentes. O projeto define nome/versão e cena inicial; a cena guarda ambiente e objetos; um save guarda progresso do jogador. As cenas do editor e os pacotes exportados ainda não têm inventário, coleta ou saves de progresso. Esses sistemas continuam no jogo original da ilha e serão integrados às cenas em uma etapa posterior.

### Renomear uma cena

Use **Renomear cena**, em Propriedades, para atualizar o nome interno e o arquivo juntos. O diálogo mostra o novo arquivo antes de confirmar. Em uma cena já salva, a ação grava as alterações pendentes, mantém o arquivo na mesma pasta, preserva os recursos e referências Blender e retira o nome anterior. Se for a cena inicial, atualiza também o manifesto do projeto. O seletor Cenas usa o novo arquivo automaticamente. A renomeação do arquivo não é desfeita por Ctrl+Z; o histórico continua disponível para editar o conteúdo.

Em uma cena ainda não salva, Renomear apenas muda o nome e a sugestão de arquivo; o primeiro Salvar continua pedindo um destino. Alterar somente **Nome da cena** não renomeia o arquivo, conforme a dica do campo. **Salvar como** continua sendo uma cópia e não troca automaticamente a cena inicial do projeto.

Nomes podem conter espaços e acentos. Barras, caracteres de controle, símbolos proibidos e nomes reservados pelo Windows são recusados. Renomear não substitui outra cena existente. Para mudar apenas maiúsculas/minúsculas em um arquivo existente no Windows, use primeiro um nome intermediário. As cenas novas não são gravadas automaticamente ao criá-las. Para aparecerem no seletor, mantenha-as diretamente na pasta `Scenes/` do projeto.

### Como funciona a exportação

O pacote contém `Jogar.exe`, `game.json`, `Data/Inicial.scene.json`, os GLBs usados pela cena inicial, instruções e as licenças disponíveis com o runtime. Personagem e animações já estão embutidos no executável. Fontes Blender e C++ não são necessários para jogar. Nome do jogo define o título da janela; versão fica no manifesto e nas instruções. Ainda não há ícone/versão personalizados nos recursos do executável Windows, instalador ou troca de cenas durante o jogo.

**Exportar usa o runtime C++ previamente compilado** de [tools/runtime](../tools/runtime/). Modificar objetos, materiais nos GLBs ou ambiente só exige salvar/exportar novamente. Alterações no código da engine ou das mecânicas exigem executar [build.ps1](../scripts/build.ps1), que também compila e atualiza esse runtime. Ainda não há botão para executar o compilador C++ dentro do editor. Quem recebe o pacote final não precisa de compilador, Blender ou editor.

A exportação é preparada numa pasta temporária ao lado do destino e publicada apenas depois da cópia completa. Caminhos são relativos. Recursos não utilizados são omitidos. Salvar como gera uma nova pasta de recursos para proteger cenas já gravadas; ainda não há limpeza de cópias antigas sem uso.

## Primeiro teste

1. Selecione uma plataforma na lista à esquerda ou clicando na visão 3D.
2. No painel Propriedades, arraste os valores de posição, rotação e escala. Ctrl+clique num valor permite digitar. O menu Modelo troca a malha por outro recurso da cena.
3. Use Duplicar para criar uma cópia. Excluir remove o objeto da cena, sem apagar seu GLB do disco. Desfazer/Refazer mantém até 64 estados.
4. Clique em Salvar. Uma exportação Blender é salva como uma cena separada com final `.scene.json`; o arquivo `.blender.json` permanece como fonte de reimportação.
5. Clique em Testar ou pressione F5. WASD movimenta, Shift corre, Espaço pula, Ctrl esquerdo agacha e C alterna a câmera. Esc encerra o teste e devolve a cena de edição intacta.
6. Feche e abra a cena salva usando Abrir / Importar. Ao sair ou trocar de cena com alterações pendentes, o editor oferece salvar, descartar ou cancelar.

Na edição: botão do meio orbita; Shift+botão do meio desloca; scroll ou Ctrl+botão do meio aproximam/afastam. F/ponto numérico enquadram a seleção; Home enquadra a cena. Use o menu Visão para vistas e projeções. Ctrl+S salva; Ctrl+Shift+S abre Salvar como; Ctrl+Z desfaz e Ctrl+Shift+Z refaz. Também existem botões para essas operações.

A esfera/linha verde marca o início do jogador. O painel de ambiente altera esse ponto, a cor do céu e a direção da luz. Mostrar colisões desenha as caixas usadas pela física.

## Instalar o complemento no Blender

O pacote pronto está em [FirstEngine-Blender.zip](../tools/FirstEngine-Blender.zip); o código está em [blender_addon](../scripts/blender_addon/).

1. Nas Preferências do Blender, use a opção Instalar do disco dos Complementos e escolha o ZIP. Ative First Engine Bridge.
2. Abra [clareira.blend](../assets/editor-demo/clareira.blend), ou crie um cenário próprio e salve o arquivo Blender.
3. Na visão 3D, abra a barra lateral com N e escolha a aba First Engine.
4. Selecione um objeto e use Preparar objeto selecionado. Ative Colisão por caixa para chão, plataformas e paredes. Vegetação decorativa pode ficar sem colisão.
5. Um objeto Empty chamado `PlayerSpawn` indica a posição inicial do jogador. A posição precisa estar em local livre, com apoio abaixo e espaço para o personagem.
6. Use Salvar e exportar para Engine e escolha um destino terminado em `.blender.json`. Essa operação salva também o arquivo Blender, preservando os identificadores atribuídos aos objetos.
7. No editor da engine, use Abrir / Importar ou arraste o JSON para a janela. Após novas exportações, use Reimportar Blender.

A primeira integração foi validada com Blender 5.2.1. O complemento declara Blender 4.2 como mínimo, mas outras versões ainda precisam de validação.

## Atualizar sem perder ajustes

Objetos têm IDs persistentes independentes do nome. Uma nova exportação atualiza os campos que seguem o Blender. Posição/rotação/escala, modelo, nome e colisão alterados no editor recebem marcações de ajuste local e são preservados. A transformação é tratada como um conjunto: alterar a posição preserva também a rotação e escala locais nas próximas importações.

Objetos removidos no editor não reaparecem ao reimportar. Objetos removidos no Blender saem da cena; duplicatas e recursos adicionados localmente permanecem. Nome da cena, ambiente e início do jogador configurados no editor são preservados durante a reimportação.

O complemento salva malhas GLB em `blender-assets/`, ao lado do manifesto. Os nomes incluem uma assinatura do conteúdo; exportar não sobrescreve uma malha que já esteja sendo usada por uma cena salva. Versões anteriores podem permanecer nessa pasta; ainda não há ferramenta de limpeza de recursos sem uso.

Também é possível importar um GLB estático diretamente. Com um projeto aberto, o editor usa a biblioteca persistente da T02; **Importar GLB** apenas registra o recurso, enquanto **Abrir / Importar** também acrescenta um objeto. Em uma cena avulsa, o fluxo anterior copia o arquivo para `imported/`, ao lado da cena, e acrescenta um objeto. O GLB deve incluir suas texturas e buffers. Mantenha a cena e suas pastas de recursos juntas ao mover o projeto. Salvar como usa referências relativas e copia os recursos para uma subpasta `resources/` junto da cena; a fonte Blender continua como referência para reimportação.

## Limites desta etapa

- Cenas de objetos estáticos: a ilha procedural continua no jogo original e ainda não é editável por essa interface.
- Colisão por caixas alinhadas ao mundo. Girar um objeto aumenta a aproximação da caixa; rampas, cavernas e formas côncavas precisam de colisão por malhas no futuro.
- Materiais exibem cor/textura-base e iluminação direcional simples. O renderizador do editor ainda não reproduz todos os materiais, sombras e efeitos do jogo da ilha nem toda a aparência do Blender.
- Modificadores são avaliados na exportação. Para Geometry Nodes com instâncias, realize as instâncias antes de exportar. Escalas negativas e transformações com cisalhamento devem ser aplicadas no Blender.
- Personagens com esqueleto continuam no importador de animações existente; não são importados como decoração estática.
- A simulação da cena é temporária: não cria ou altera saves pessoais, inventário ou partidas da ilha. Salvar cena grava o ambiente, não o progresso do personagem.
- Ainda não há edição de terreno ou compilação C++ pela interface. Materiais são editáveis pela seção Materiais do inspetor. O pacote exportado executa a cena inicial com as mecânicas compartilhadas de movimentação.

## Estrutura para continuar desenvolvendo

[SceneDocument](../src/engine/SceneDocument.hpp) guarda dados sem depender de uma janela. [SceneRenderer](../src/engine/SceneRenderer.hpp) carrega recursos GLB e desenha instâncias. [SceneSession](../src/game/SceneSession.hpp) reutiliza controlador, câmera, manequim e animações. [EditorPersistence](../src/editor/EditorPersistence.hpp) coordena destinos, revisões, trava e gravação com restauração. [EditorApp](../src/editor/EditorApp.cpp) reúne interface, seleção, histórico, salvamento e simulação. [ProjectDocument](../src/engine/ProjectDocument.hpp) cuida do projeto, primitivas, cópia de recursos e exportação. [AssetLibrary](../src/engine/AssetLibrary.hpp) mantém o catálogo persistente, as assinaturas e a publicação das cópias GLB. [RuntimeMain](../src/game/RuntimeMain.cpp) inicia o jogo distribuído a partir do manifesto junto do executável.

[RecoveryStore](../src/editor/RecoveryStore.hpp) mantém cópias atômicas e travas de sessão; [RecoveryPanel](../src/editor/RecoveryPanel.cpp) liga o intervalo, a restauração e o diálogo. [RecentProjects](../src/editor/RecentProjects.hpp) mantém o registro de aberturas sem alterar arquivos do projeto; [StartScreen](../src/editor/StartScreen.cpp) apresenta os comandos e a lista. [EditorLayout](../src/editor/EditorLayout.hpp) calcula os limites dos painéis, grava as preferências e define os escopos de atalhos. [EditorMessages](../src/editor/EditorMessages.hpp) guarda o histórico limitado; [EditorPanels](../src/editor/EditorPanels.cpp) desenha as divisórias e o diagnóstico. Essas preferências e mensagens são ferramentas de autoria e não fazem parte da cena ou do runtime.

O editor lê JSON v1–v9 e grava v9 quando há corpo físico, gatilho ou filtros personalizados; grava v8 quando há caixas orientadas/malhas; grava v7 quando há configuração de personagem, v6 quando há luzes/configurações de iluminação, v5 quando há apenas materiais, v4 com vínculos de prefab ou v3 sem esses dados, unidades em metros, Y vertical, rotações quaternion XYZW e escalas positivas. Posição/rotação/escala são locais ao pai; [SceneGraph](../src/engine/SceneGraph.hpp) calcula a transformação mundial compartilhada entre desenho, raios, seleção e colisão. [SceneComponents](../src/engine/SceneComponents.hpp) reúne catálogo, operações de presença/dependência e limites locais dos componentes. Na estrutura C++, os campos legados `asset` e `collision` continuam sendo os indicadores canônicos de presença, acompanhados pelas opções novas; o JSON v3 agrupa cada parte sem duplicar valores. A forma de colisão define caixa alinhada legada, caixa orientada ou triângulos reais da malha, usando a transformação mundial. IDs, referências, vetores, limites, rotações e versão são validados antes de aplicar uma cena. A gravação substitui o arquivo anterior somente após concluir o temporário.

Os manipuladores usam [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo), com versão fixada, fontes e licença MIT em [third_party/imguizmo](../third_party/imguizmo/). [ObjectSelection](../src/editor/ObjectSelection.hpp) mantém membros/ativo/intervalo e operações atômicas do conjunto; [ObjectControls](../src/editor/ObjectControls.cpp) conecta os comandos à interface/histórico. [HierarchyPanel](../src/editor/HierarchyPanel.cpp) apresenta a árvore e os controles de parentesco; [SceneGraph](../src/engine/SceneGraph.cpp) valida e compõe as transformações e operações estruturais. [TransformTools](../src/editor/TransformTools.hpp) cuida da conversão de matrizes, apoio, encaixe e histórico de arrastos. [ModelPlacement](../src/editor/ModelPlacement.hpp) calcula o contato e a posição da base; [ModelDrag](../src/editor/ModelDrag.cpp) gerencia prévia, cancelamento e confirmação de inserções.

O editor usa [Dear ImGui](https://github.com/ocornut/imgui), [rlImGui](https://github.com/raylib-extras/rlImGui) e [nlohmann/json](https://github.com/nlohmann/json). As versões de ImGui/rlImGui estão fixadas por commit e SHA-256 em [EditorDependencies.cmake](../cmake/EditorDependencies.cmake); as licenças estão em [third_party/licenses](../third_party/licenses/).

A compilação normal em [build.ps1](../scripts/build.ps1) atualiza o jogo, o editor e o runtime de exportação. Os testes somam 735 verificações em 30 grupos, incluindo 17 de materiais, 12 de iluminação, 13 de personagem e quatro da ponte simulada sem GPU, além de sete de materiais, nove de iluminação e 22 de personagens/física/terreno/água na GPU. As demais são: 105 regressões anteriores, 11 de cenas/editor/velocidades, 10 de projetos/exportação, 30 de transformação/navegação/posicionamento, 9 de interação com o ImGuizmo, 9 de nomes/arquivos de cena, 8 de catálogo do projeto, 10 de importação/identificação de recursos, 13 de layout/mensagens/atalhos, 11 de projetos recentes, 17 de recuperação, 11 de persistência coordenada, 18 de seleção/controle dos objetos, 21 de hierarquia, 24 de componentes, 36 de prefabs e 145 de fluxo do editor, 28 de colisão estática, 39 de corpos/gatilhos/camadas, 30 de terreno e 24 de água/ambiente, além de 41 de áudio sem dispositivo e uma integração real com saída de som em silêncio. No total, 551 verificações não dependem da GPU nem do dispositivo; as 145 de fluxo abrem um contexto gráfico oculto e usam os widgets e o backend de desenho reais do editor, com apenas o seletor nativo de arquivos substituído por respostas de teste. Dezessete testes de recuperação cobrem snapshots/datas/caminhos, proteção entre processos, substituição atômica, cenas novas e configurações pendentes, ignorar preservando originais, metadados inválidos, falhas de publicação e saída real sem destrutores. Onze fluxos gráficos de recuperação cobrem intervalo, bloqueios, oferta, cancelar/ignorar/restaurar, persistência explícita, cenas novas, arquivos/recursos ausentes, descarte, falha de gravação/repetição, comando manual e proteção da edição atual, incluindo janela menor. Onze novos testes de recentes cobrem persistência, ordem/deduplicação, UTF-8, caminhos, limite de entradas, remoção, arquivos ausentes/corrompidos e falhas de gravação. Doze novos fluxos gráficos cobrem abertura, criação/cancelamentos, retomada, avisos/remoção, troca protegida, falhas de manifesto/recurso/preferência, retorno, saída, busca e janela menor. As regressões da interface verificam divisórias, persistência e restauração do layout, mensagens de importação com contexto, filtros, busca, limpeza, foco de atalhos, janela menor e manutenção do arraste após redimensionar. As regressões do arraste verificam cancelamentos, apoio nos triângulos transformados, instâncias compartilhadas, desfazer/refazer, persistência/exportação, projeções e tratamento de arquivos alterados ou inválidos. As regressões cobrem órbita, pan em pixels, zoom, polos, enquadramento, seis vistas, troca de projeção e arrastos ortográficos. A regressão de arrasto desenha uma imagem no canvas e usa a mesma regra de bloqueio da aplicação; verifica que a captura de uma janela imóvel pelo ImGui não interrompe o gesto. A consolidação acrescenta cobertura de destinos reservados, revisões de arquivos, exclusividade de escrita, falha em cada publicação/retorno byte a byte dos originais, limpeza dos recursos da tentativa, conflitos entre sessões, troca malsucedida sem perda de metadados, recentes mesclados, recuperação antiga e restauração seguida de reabertura/exportação. As regressões da T07 cobrem clique/intervalo/ativo, proteção integral, pivô, movimentos sem acúmulo, rotação com encaixe, escala uniforme, cancelamento, limites, IDs e tombstones, grade/apoio abaixo de Y=0, 1.500 selecionados, persistência/compatibilidade/reimportação e isolamento do runtime. Três gestos do ImGuizmo e oito fluxos gráficos exercitam os controles reais, atalhos, recuperações e exportação. A T08 acrescenta 21 verificações de hierarquia e sete fluxos gráficos: composição e ordem, validação/ciclos, preservar mundo/local, grupos vazios e agrupamento, manipulação sem duplicar efeitos, herança das proteções, subárvores, persistência v1/v2, reimportação, raios/caixas e recuperação/exportação. Para validar a renderização sem interação:

```powershell
.\Editor.exe --smoke-test --screenshot inicio.png
.\Editor.exe --demo --smoke-test --screenshot editor.png
.\Editor.exe --smoke-test --play --screenshot editor-teste.png
.\Jogar.exe --scene assets/editor-demo/clareira.blender.json --smoke-test
```

O andamento está em [Tarefas do editor e da engine](tarefas.md). T01–T16 e a consolidação da Etapa B foram aprovadas. **T17 — Água configurável e integração do ambiente** está **Aguardando validação** na versão 0.38.0; T18 não foi iniciada. A lista define entregas e critérios até a primeira versão funcional da engine; cada tarefa deve ser satisfatória antes de avançarmos à seguinte.


Para automatizar criação e exportação:

```powershell
.\Editor.exe --create-project D:/Projetos/MinhaExploracao --title "Minha exploracao"
.\Editor.exe --project D:/Projetos/MinhaExploracao/Projeto.engine.json --export D:/Jogos/MinhaExploracao-v1
```

O primeiro comando exige uma pasta nova/vazia; o segundo exige um destino inexistente e cria um contexto gráfico oculto para validar as malhas. Os comandos retornam código diferente de zero em caso de erro. Para conferir o pacote, execute seu `Jogar.exe --smoke-test`; ele deve imprimir `EXPORTED_GAME_SMOKE_OK`. Em caso de falha ao iniciar, o runtime tenta gravar `erro-jogo.txt` junto do executável.

A T09 acrescenta 24 verificações de componentes/migração e oito fluxos gráficos do inspetor, incluindo campos numéricos, ativação independente, dependências, recurso, histórico, sessão temporária e recuperar → salvar → exportar. O pacote de teste inclui modelo desativado com caixa manual e um objeto só com colisão.

A T10 acrescenta 32 verificações de prefabs e oito fluxos gráficos, incluindo base apoiada, IDs, instâncias, valores locais, origem/revisões, estrutura, desfazer, portabilidade, proteção, recuperação e exportação sem vínculos de autoria.





## T19 — Comportamentos e eventos configuráveis

**0.41.0 — Concluída pelo avanço para a T20.** Primeira implementação por componentes prontos, sem linguagem de scripts e sem objetivos de jogo. Abra o [laboratório de interações](../assets/behavior-demo/Projeto.engine.json) e pressione F5. E alterna a luz amarela à frente; entrar/sair da área azul à esquerda controla a outra luz. F6 mostra os últimos eventos. [Roteiro da demonstração](../assets/behavior-demo/README.md).

### Configurar um objeto

1. Selecione o objeto. Em **Objeto → Componentes → Adicionar componente**, escolha **Comportamento**.
2. Ative a interação E e defina texto e alcance (0,5–6 m), se quiser ativação manual. Durante o jogo é necessário mirar e estar próximo; a distância é medida do jogador, inclusive na terceira pessoa. Colisões sólidas bloqueiam a interação através de paredes. A seleção usa os limites locais do modelo/colisão, transformados pela hierarquia; não faz seleção de triângulos finos.
3. Clique em **Adicionar regra**. Escolha **Interagir (E)**, **Entrar no gatilho** ou **Sair do gatilho**. Para eventos de área, adicione **Colisão**, habilite-a e marque **Gatilho**. A opção **Apenas o jogador ativa** impede ativação por corpos físicos; desmarque para aceitar outros objetos detectados pelas camadas/máscaras da física.
4. Escolha **Sempre**, **Se estado estiver ligado** ou **Se estado estiver desligado**. A condição consulta o estado lógico do objeto que recebeu o evento, capturado antes da primeira ação desse evento. Todos os ramos desse evento usam a mesma captura, evitando que acender e apagar ocorram juntos.
5. Adicione ações e selecione os alvos: **Alternar/Acender/Apagar luz**, **Tocar/Parar som**, **Alternar/Ligar/Desligar estado**. **Este objeto** é o próprio dono da regra. Luz exige Luz pontual; tocar exige Fonte sonora habilitada com WAV. Desative **Tocar ao iniciar** na fonte para que ela aguarde o evento. Tocar reinicia a voz daquela fonte; parar não interrompe sons de outros objetos.
6. **Salvar** preserva a configuração; **F5** testa e **Esc** retorna. **F6** abre/fecha o histórico de execução, também no jogo exportado. E continua sendo Escala durante a edição; vira Interagir durante o teste. Nenhum atalho existente precisa ser substituído.

**Adicionar → Adicionar exemplo de mecanismo** cria um interruptor com duas ações (alternar luz e estado) e sua luz perto do início do jogador. É uma única ação de desfazer. Os objetos podem ser editados normalmente; a colocação inicial não ajusta automaticamente o relevo.

### Estado, referências e diagnóstico

- **Estado inicial ligado** define o início da simulação; o estado lógico é independente do estado inicial da luz. Uma condição ligado/desligado não consulta automaticamente a luz. Configure ambos coerentemente ou use ações explícitas.
- **Intervalo** é um bloqueio de 0–60 s por tipo de evento no mesmo componente; entrada e saída têm intervalos independentes. Pausa não avança esse relógio. **Executar uma única vez** consome o componente inteiro após o primeiro evento que executa uma ação; as demais regras também deixam de executar até reiniciar.
- Regras executam na ordem exibida, e ações na ordem de criação. Alterar o estado de outro mecanismo não dispara outro evento. Não há encadeamento recursivo ou ciclos de chamadas.
- Alvos são IDs estáveis. Renomear preserva referências; duplicar um conjunto religa os alvos internos às cópias e mantém referências externas. Para criar/publicar um prefab, inclua todos os alvos na seleção, inclusive os de regras desativadas; um prefab não guarda referências externas à sua árvore. Instanciar e atualizar remapeiam IDs; ajustes locais seguem as regras dos prefabs.
- Excluir um alvo ou remover seu componente permite continuar editando, desfazer e salvar o rascunho. O inspetor aponta o problema. **Testar** e **Exportar** rejeitam regras ativas incompletas antes de substituir a sessão ou gerar um pacote. Corrija o alvo/componente ou desative a regra/comportamento. Uma regra vazia deve ser completada ou desativada; um componente sem regras pode servir apenas para guardar estado.
- Formato **v13** acrescenta comportamento e seu ajuste local, incluindo bases de prefabs. Cenas sem esse recurso continuam no menor formato necessário. Salvar/reabrir, recuperação, cópia portátil, reimportação Blender e desfazer/refazer preservam a configuração. Versões antigas do editor não abrem v13.

### Limites desta entrega

Até **256 componentes**, **oito regras por componente**, **oito ações por regra**, **128 eventos e 256 ações por quadro**, com histórico limitado a 12 mensagens (seis visíveis). Excedentes são ignorados com aviso no F6; divida mecanismos muito grandes. Os gatilhos usam os subpassos da física; permanência não repete a entrada, e o histórico visual truncado não reenvia eventos. Mantém-se a limitação física de áreas estreitas e corpos muito rápidos.

Não há scripts, editor visual de nós, eventos agendados, animação de portas/plataformas cinemáticas, alteração de colisores durante a simulação ou salvamento do estado temporário. Para demonstrar o mecanismo foi usada luz, cujo estado é coerente com o renderizador. Sons continuam sujeitos aos limites da T18. Transições foram acrescentadas na T20 abaixo. Progresso persistente é T22 e inventário T21; essas duas tarefas permanecem pendentes.


## T20 — Transição entre cenas

**0.42.0 — Aguardando validação.** Ação **Trocar cena** nos comportamentos e componente **Ponto de entrada**, compartilhados entre Testar e runtime. [Demonstração Praia/Floresta](../assets/travel-demo/Projeto.engine.json), [roteiro](../assets/travel-demo/README.md).

### Conectar duas cenas

1. Crie e salve as duas cenas dentro do mesmo projeto. Use nomes claros, como Praia e Floresta.
2. Abra o destino. Use **Adicionar → Criar ponto de entrada**, ou selecione um objeto e adicione **Objeto → Componentes → Ponto de entrada**. Mova sua origem até os pés do jogador, em espaço livre, e gire em Y para orientar a seta verde na direção de chegada. Evite inclinação que deixe a seta vertical. Salve a cena.
3. Abra a origem e selecione a porta/placa/área. Adicione **Comportamento**, crie uma regra e escolha **Interagir (E)** ou **Entrar no gatilho**. Para entrada automática, acrescente Colisão ativa marcada como Gatilho; desative a interação E se não a usar.
4. Adicione a ação **Trocar cena**, selecione a **Cena de destino** e depois o **Ponto de entrada**. O seletor lista cenas de todas as subpastas do projeto. **Início padrão da cena** usa a posição inicial do jogador e direção padrão para frente; um ponto nomeado usa seu ID e transformação mundial, incluindo pais.
5. Salve a origem. Repita o processo no outro sentido, criando um retorno. Pressione F5 e teste o percurso. Um quadro de carregamento aparece antes da troca; o teste permanece associado à cena editada, que não é alterada pela viagem. O nome no canto da visão identifica a área em execução. Esc retorna à autoria original.

Renomear o rótulo de um ponto não quebra a ligação: o alvo usa ID. Remover o componente/ponto deixa a referência inválida, com diagnóstico no inspetor, no Testar e na exportação. Alterações da cena de destino só aparecem no seletor depois de salvá-la. O catálogo pode precisar de **Atualizar** se o arquivo foi criado por outro programa.

**Renomear arquivo de cena:** para preservar conexões, o editor impede a operação se outra cena do catálogo aponta para esse arquivo, inclusive em regras desativadas. Altere/remova esses destinos antes de renomear, depois configure o caminho novo. Autorreferências da própria cena são ajustadas ao renomear. Arquivos externos ao catálogo/projeto não podem ser atualizados automaticamente. Não renomeie cenas conectadas pelo Explorador sem corrigir os destinos.

### Continuidade e falhas

- Entre áreas, continuam o modo da câmera, zoom, inclinação vertical e volume. A direção horizontal segue a entrada; velocidade, salto e agachamento recomeçam na nova posição. Mantenha a entrada livre de paredes e do piso e afastada de saídas automáticas.
- Cada cena guarda em memória seus estados lógicos de comportamento, consumo da opção Uma única vez, intervalos, luzes ligadas/desligadas e quais fontes em loop estavam ativadas. Os relógios locais não avançam enquanto a área está descarregada. Sons pontuais não são retomados no meio da reprodução.
- Corpos físicos, terreno e demais recursos recomeçam dos dados salvos da cena ao retornar; transformações/velocidades físicas não fazem parte desta memória. Gatilhos registram a chegada do jogador novamente; ações de entrada podem portanto atualizar luzes/estados restaurados. Persistência completa e em disco pertence à T22. Inventário entre cenas entra na T21.
- Uma chegada suprime novas trocas por 0,35 s, inclusive entradas de gatilho no momento de aparecer. Permanecer dentro da área não repete a entrada: saia e entre novamente para ativar. Isso evita um ciclo infinito de portais sobrepostos. E funciona após esse intervalo.
- A primeira troca aceita encerra o restante das ações daquele evento. Coloque som/estado que devam acontecer na origem antes de Trocar cena. Só eventos do jogador transportam o jogador; objetos físicos não provocam essa ação. Evento de saída não aceita Trocar cena nesta entrega.
- Antes do Testar, todas as conexões ativas são verificadas. Se um destino muda ou desaparece depois de iniciar, a tentativa mantém a cena atual e apresenta erro. Um mecanismo de execução única não é consumido por uma falha de carregamento; corrigir/restaurar o arquivo permite tentar de novo. O renderer, física, personagem e áudio do destino são preparados antes da substituição normal. Textos de erro detalhados também vão para Mensagens no editor.
- Parar e iniciar outro teste, ou Reiniciar no jogo exportado, limpa as visitas e volta às configurações de autoria. O editor não grava automaticamente os estados do teste nos arquivos de cena.

### Exportação, compatibilidade e limites

A exportação parte da cena inicial e percorre as referências ativas, com proteção contra ciclos Praia → Floresta → Praia. Valida os recursos de **todas** as cenas incluídas antes de publicar a distribuição; falhas não substituem pacotes anteriores. Os caminhos são reescritos para os arquivos da pasta Data, com nomes internos únicos, e todos os recursos usados acompanham o pacote. Cenas sem conexão ativa não são incluídas. Referências de trocas desativadas que não fazem parte do pacote são limpas somente na cópia exportada; o projeto original é preservado.

Formato **v14** acrescenta destino/entrada das ações e o componente Ponto de entrada, inclusive seus ajustes locais e bases de prefabs. Cenas anteriores continuam abrindo e só usam v14 se precisarem desses dados. Prefabs podem conter portais, mas o destino e o ID da entrada pertencem à outra cena e não são remapeados como alvos locais. A exportação achata os vínculos como antes.

Até **64 cenas conectadas** e **64 MiB de JSON** no conjunto validado, além dos limites de cada cena/recurso. Destinos precisam estar dentro da raiz do projeto (incluindo a verificação do caminho real de links/junções). Cenas avulsas usam a pasta da cena como raiz. Carregamento é síncrono entre quadros, com um aviso visual; cenas grandes podem causar pausa. Não há carregamento contínuo, streaming, transição com movimento entre portais, telas de carregamento personalizadas ou edição de outras cenas durante o teste. Não foram acrescentados objetivos, coleta ou salvamentos de progresso.


## T21 — Coleta e inventário nas cenas editáveis

A versão 0.43.0 integra os itens e o inventário de 16 slots às cenas criadas no editor e ao runtime exportado, sem impor objetivos ou vitória. [Demonstração](../assets/collectible-demo/Projeto.engine.json), [roteiro](../assets/collectible-demo/README.md).

### Criar e configurar um coletável

Use **Adicionar → Criar item coletável** para inserir uma pequena relíquia de exemplo perto do início do jogador. Também é possível selecionar um objeto e acrescentar **Objeto → Componentes → Coletável**. Configure coleta ativa, nome no inventário, tipo/ícone, cor do ícone e alcance de 0,5 a 6 metros. O material do modelo continua sendo editado em Materiais; cor/tipo do inventário não mudam a aparência 3D.

Cada objeto coletado fornece uma unidade e ocupa um slot. Modelo, colisão e física são independentes: o item pode ser visual, sólido ou um corpo dinâmico. Um pai pode reunir as peças visuais do item; ao coletar, seus filhos, colisões, luzes, sons e comportamentos são retirados da simulação. Coletáveis ativos dentro de outros coletáveis ativos são diagnosticados. O item ou um filho precisa ter Modelo ativo; um rascunho sem visual pode ser salvo, mas bloqueia Testar/Exportar enquanto a coleta estiver ativa.

O componente participa do desfazer/refazer, salvar/reabrir, recuperação, duplicação, reimportação e ajustes locais de prefabs. O JSON usa v15 apenas quando necessário e continua lendo as versões anteriores. As referências usam IDs dos objetos, independentes de seus nomes.

### Testar, coletar e organizar

- **F5:** iniciar o teste no editor.
- **E:** coletar o item na mira, dentro do alcance medido dos olhos. Paredes bloqueiam tanto a visão da câmera quanto o caminho até o jogador. Entre item e mecanismo, a interação mais próxima recebe E; no mesmo objeto, Coletável tem prioridade.
- **Tab:** abrir/fechar o inventário. A simulação fica pausada enquanto ele está aberto.
- **Mouse:** clicar no item e depois no slot de destino. Se ocupado, os dois itens trocam de posição. Cliques fora dos slots não descartam itens.
- **Esc:** fechar o inventário; fora dele, parar o teste no editor ou alternar a pausa no jogo exportado.

Se os 16 slots estiverem ocupados, a coleta avisa que o inventário está cheio e preserva o item no mundo. Não há empilhamento, descarte, equipamento ou crafting nesta entrega. O painel se ajusta às dimensões da visão 3D e também funciona no pacote exportado.

### Continuidade e distribuição

O inventário e a organização dos slots acompanham o jogador entre as áreas da T20. Cada cena guarda seus próprios IDs coletados durante a sessão, inclusive quando duas cenas usam IDs iguais. Ao voltar, itens coletados e suas colisões continuam ausentes. Uma transição que falha conserva inventário e coleta. Os corpos físicos restantes não são reiniciados ao coletar outro objeto.

Salvar a cena no editor grava **autoria**, não o progresso do teste. Parar/Testar ou Reiniciar limpa a sessão e restaura os itens. Salvamentos em disco serão tratados na T22. Os limites anteriores de transições continuam; até 1024 componentes Coletável por cena, com nome de até 96 bytes e uma unidade por slot.

A exportação valida os coletáveis de todas as áreas conectadas antes de publicar e conserva os dados no pacote. A [demonstração Praia/Floresta](../assets/collectible-demo/README.md) usa cinco tipos de ícone e recursos próprios simples para testar a mecânica.


## T22 — Salvamentos de progresso do projeto

A versão 0.44.0 acrescenta partidas independentes às cenas editáveis e ao runtime exportado. [Projeto de demonstração](../assets/progress-demo/Projeto.engine.json), [roteiro](../assets/progress-demo/README.md). A autoria da cena e o progresso do jogador continuam separados.

### Salvar, continuar e excluir

No **modo Testar do editor**, use **F8** ou o botão **Partidas (F8)**. No **jogo exportado**, o menu aparece no início; **Esc** ou F8 abre durante a exploração. Tab/Esc continua fechando primeiro o inventário quando ele está aberto. No editor, Esc sai dos menus antes de encerrar o teste.

O menu oferece **Continuar**, **Novo jogo**, **Salvar partida**, **Salvar como nova partida**, **Carregar partida** e **Sair do jogo/Encerrar teste**. Setas e Enter movem/ativam a seleção; o mouse também funciona. A simulação e o áudio pausam enquanto o menu está aberto.

- **Salvar partida:** cria um slot quando a sessão ainda não tem um; depois atualiza somente o slot carregado/ativo.
- **Salvar como nova partida:** cria outro arquivo e passa a usá-lo como slot ativo, conservando a versão anterior.
- **Novo jogo:** pede confirmação e limpa a sessão em memória, sem excluir partidas salvas. A confirmação começa em Cancelar; o primeiro Salvar da nova sessão cria outro slot.
- **Carregar partida:** mostra uma lista com data/hora, identificação curta e área. Setas/scroll percorrem a lista. Carregar retoma a área e a posição gravadas, sem substituir a cena de autoria aberta no editor.
- **Excluir:** selecione uma partida em Carregar e use **Delete** ou o botão de exclusão. A confirmação fixa o alvo escolhido e começa em Cancelar. Também é possível excluir arquivos regulares corrompidos/incompatíveis. Excluir o slot ativo conserva a sessão em memória e desvincula o arquivo; o próximo Salvar cria outro slot.

Não há salvamento automático ao fechar. Salvar a cena pelo editor não salva o progresso do jogo. Os atalhos de salvar autoria continuam bloqueados durante a simulação.

### O que a partida guarda

O arquivo registra cena atual, posição, velocidades horizontal/vertical, salto, postura/agachamento, estado da água, direção do personagem, câmera/zoom/inclinação e volume. Os 16 slots conservam itens e posições vazias. A origem de cada item é a cena lógica, permitindo que áreas diferentes usem IDs de objeto iguais.

Cada área visitada guarda tempo local, itens coletados, estados lógicos, execução única/intervalos de mecanismos, luzes, ativação de loops e posições/rotações/velocidades/repouso dos corpos físicos. A T22 também faz os corpos físicos sobreviverem às viagens durante a sessão, ampliando a continuidade da T20. Carregar inicializa as sobreposições físicas sem repetir os eventos de entrada já executados.

Sons pontuais e o ponto exato de reprodução de loops/animações não são serializados. Loops ativos reiniciam no começo; animação volta a acompanhar o movimento salvo. Modelos, texturas, terrenos e configurações vêm do projeto; o save não duplica esses recursos. Não há edição de terreno durante a exploração nesta versão.

### Identidade, local e distribuição

Projetos novos recebem uma identidade explícita no manifesto v2. A exportação conserva essa identidade e um mapa dos nomes lógicos das cenas, mesmo quando os arquivos internos recebem outros nomes. Assim, mover a distribuição não perde acesso aos saves. Projetos v1 continuam abrindo e usam uma identificação de compatibilidade derivada do manifesto/cena inicial; mudar essa base pode separar sua biblioteca. Para outro jogo independente, crie um projeto novo com identidade própria.

Por padrão:

- Jogo distribuído: `%LOCALAPPDATA%/FirstEngine/Games/<id-do-projeto>/Saves`.
- Testar do editor: `PlaySaves/<id-do-projeto>/Saves` dentro do perfil do editor, normalmente `%LOCALAPPDATA%/FirstEngine`.

As bibliotecas são separadas para os testes não sobrescreverem partidas do jogo distribuído. O formato é portátil entre fonte/pacote compatíveis; não há cópia automática entre esses perfis. O runtime aceita `--saves-dir caminho` para perfis de teste próprios. A ilha antiga conserva seus arquivos e menus anteriores em outra biblioteca.

### Compatibilidade e falhas

O progresso usa JSON v1, com limite de 16 MiB, 64 áreas visitadas e 128 partidas por biblioteca. Há validação de tipos, valores finitos, IDs/componentes, slots e correspondência entre coleta e inventário. Cenas e recursos recebem assinaturas de conteúdo, normalizando caminhos da distribuição. Se o conteúdo do projeto mudar, saves anteriores podem ser marcados incompatíveis; não são apagados nem migrados silenciosamente. Alterações externas durante a sessão também impedem salvar/carregar até reabrir o teste.

Arquivos corrompidos ou de versão desconhecida aparecem com diagnóstico, conservando os demais slots. A restauração valida o estado e prepara os recursos antes de substituir a sessão. Gravação usa arquivo temporário e substituição atômica no Windows; uma falha preserva o save anterior. Uma trava exclusiva coordena gravações/exclusões entre instâncias. Caminhos/identificadores inválidos, links e junções na biblioteca são recusados. A última gravação bem-sucedida de um mesmo slot é a que prevalece; use partidas independentes ao testar instâncias simultâneas.


## T23 — Interface do jogo configurável

A versão 0.45.0 acrescenta a aba **Interface**, separada das preferências de layout do editor. A configuração pertence à cena, acompanha Salvar/Salvar como, histórico, recuperação, reimportação e exportação. Cenas anteriores continuam usando o padrão sem gravar uma configuração artificial. [Demonstração](../assets/interface-demo/Projeto.engine.json), [roteiro](../assets/interface-demo/README.md).

### Criar e testar

Na aba Interface, use **Criar interface editável**. **Prévia do HUD na visão 3D** mostra imediatamente os elementos e seus vínculos com dados ilustrativos; não executa mecanismos nem modifica partidas. F5 testa dados reais. A prévia é uma preferência temporária da janela, não um componente do jogo. A aba selecionada é preservada no layout.

**Tema e acessibilidade** ajusta escala (0,75–1,50), cores de texto, texto secundário, destaque, painel e fundo de pausa. Controles independentes mostram/escondem mira, indicação de interação, avisos de coleta e estado da água. Os elementos personalizados têm sua própria cor; editar o tema não substitui essas cores. A escala se reduz quando necessário para caber no viewport. Cores escolhidas pelo autor precisam manter contraste adequado.

**Elementos do HUD** permite adicionar/remover textos e painéis, selecionar um elemento e editar visibilidade, âncora, deslocamento, largura/altura, tamanho de fonte e cor. Há nove âncoras; a posição é relativa ao ponto correspondente do elemento e da visão, com margem e contenção dentro da tela. Desenhar antes/depois muda a ordem das camadas. Coloque um painel antes dos textos sobre ele. Use **Editar HUD em 2D** para selecionar e arrastar elementos na prévia.

Textos são de uma linha, até 256 bytes; Enter ou sair do campo confirma. Vínculos entre chaves são substituídos por dados atuais, sem linguagem de script:

| Vínculo | Valor |
|---|---|
| `{scene}` | Nome da área atual |
| `{used}` / `{capacity}` / `{free}` | Slots usados, capacidade e espaços livres |
| `{volume}` | Volume do áudio, em porcentagem |
| `{camera}` | Primeira ou terceira pessoa |
| `{water}` | Água rasa/nadando, ou texto vazio fora da água |

Vínculos desconhecidos/incompletos são recusados; a edição anterior é preservada. Os valores são tratados como texto, sem interpretação recursiva. Não há objetivo ou contador obrigatório de progresso. Um texto como `Bolsa {used}/{capacity}` é opcional e informa apenas ocupação de inventário. Há limite de 32 elementos. Textos longos recebem reticências, preservando caracteres UTF-8.

### Menus, ações e inventário

**Menus e inventário** configura os títulos dos painéis e os seis rótulos do menu principal. **Subir/Descer** reorganiza as ações. Continuar, Novo jogo, Salvar, Salvar cópia, Carregar e Sair permanecem exatamente uma vez; mudar o rótulo não muda a função. A ordem visual corresponde à ordem de teclado e às áreas clicáveis. As confirmações e lista de partidas permanecem as da T22, com o tema configurado. No editor, o rótulo padrão de Sair é apresentado como Encerrar teste.

No Testar, F8 abre as partidas; Esc volta dos menus e fora deles encerra o teste. No runtime, Esc/F8 alterna o menu. Tab/Esc fecha primeiro o inventário. Com o inventário aberto, **setas selecionam**, **Enter escolhe o item** e **outro Enter move/troca** no destino. O mouse conserva a operação clicar no item/depois no destino. Com o inventário aberto, as setas têm prioridade sobre o controle de volume do painel F4. Fechar cancela a operação pendente; itens não são descartados. A simulação e o áudio ficam pausados durante inventário/menu.

### Editor de interface do jogo (F5-T01)

O fluxo **Telas autorais** cria interfaces independentes do jogo de demonstração. Os controles predefinidos de HUD/menu/inventário foram separados como compatibilidade e não são copiados para o canvas novo.

Em **Propriedades → Interface**, escolha **Criar interface do zero** e abra **Editor de interface do jogo**. Selecione **Telas autorais → Nova tela**; configure nome e ativação (manual, HUD sempre, pausa ou inventário). Adicione texto, botão, slot ou painel; selecione elementos no canvas, arraste para mover e use o canto para redimensionar. As propriedades permitem editar nome, texto/índice do slot, cor, visibilidade, âncora, posição, tamanho e ação.

Botões e slots podem abrir outra tela autoral, fechar a tela atual, encerrar o jogo ou ativar o comportamento de um objeto escolhido na cena. Assim, a interface chama a lógica que o desenvolvedor configurou no objeto, sem exigir ações específicas do jogo de demonstração. Uma tela configurada para **Pausa** substitui o menu de demonstração e aceita mouse, setas e Enter; navegação troca para telas próprias. Uma tela de **Inventário** aparece sobre o inventário, mostra itens reais nos slots e permite selecionar ou mover itens. A ativação **HUD sempre** desenha a tela durante o jogo. Elementos e ações são salvos com a cena e incluídos na exportação.

### Formato e limites

Telas autorais usam **cena v19**. Cenas v1–v18 continuam legíveis; interfaces anteriores são mantidas no formato legado e não são convertidas em telas autorais automaticamente. ID do projeto e JSON de progresso não mudam. Reimportação, histórico e recuperação usam a serialização da cena.

Ao viajar ou carregar, a interface passa a ser a da cena atual. Exportar inclui os dados de todas as áreas conectadas. A implementação e seus limites aguardam validação integrada de criação, navegação, persistência e runtime.

### Formato e limites

Em **Elementos do HUD → Inserir atalho**, escolha a ação para acrescentar seu vínculo ao texto. Por exemplo, **Usar {key:interact}** mostra **Usar F** quando Interagir está configurado como F. A prévia e o jogo usam os controles do projeto. Para adaptar textos personalizados de cenas antigas, substitua as letras fixas pelos vínculos desejados. A lista de saves, confirmações e grade de 16 slots têm estrutura fixa. Ícones continuam representando os tipos de item existentes; painéis de diagnóstico F3/F4/F6 e erros conservam sua apresentação técnica. A ilha procedural anterior mantém sua própria interface.


## Grupo de uma fonte sonora

Selecione a fonte e abra **Propriedades → Fonte sonora → Grupo da fonte**. Escolha **Ambiente**, **Passos** ou **Interações**. **Repetir** controla a duração da reprodução independentemente do grupo. Por exemplo, um canto de pássaro pode tocar uma única vez em Ambiente e um mecanismo pode repetir em Interações. Em **Automático**, fontes repetidas usam Ambiente e as demais usam Interações. Cenas antigas abrem nesse modo. Salvar e exportar preservam a escolha explícita. Use **Solo** nas propriedades de áudio da cena para conferir o resultado.
