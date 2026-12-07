# Início rápido — Editor e Engine 0.50.0

## Abrir e experimentar

1. Abra [Editor.exe](../Editor.exe). Na tela inicial, escolha **Demonstração integrada** ou abra [o projeto de exploração](../assets/engine-demo/Projeto.engine.json).
2. **F5** inicia o teste. A edição e a simulação são separadas: Parar descarta a simulação em memória, preservando os dados da cena.
3. Use **WASD** para caminhar, **Shift** para correr, **Ctrl esquerdo** para agachar e **Espaço** para pular. **C** alterna a câmera; em terceira pessoa, o scroll ajusta a distância.
4. **E** interage com mecanismos, portais e itens ao alcance. **Tab** abre a bolsa; setas/Enter movem ou trocam itens. Nenhuma missão ou contagem obrigatória de coleta foi definida.
5. No teste do editor, **F8** abre as partidas; Esc fecha a bolsa/menu e encerra o teste quando não há nenhum deles aberto. No jogo distribuído, **Esc/F8** abre e fecha o menu de pausa.
6. **Salvar partida** atualiza a ativa; **Salvar como nova partida** cria outra. **Carregar** permite escolher uma partida e **Delete** pede confirmação para excluí-la. Novo jogo preserva os arquivos anteriores. Fechar não salva automaticamente.

Perder o foco pausa o teste e libera o cursor; voltar à janela mantém o menu aberto até **Continuar**. O inventário, as áreas visitadas e o estado do mundo permanecem na sessão.

[**Jogar.exe** da raiz](../Jogar.exe) abre a ilha experimental anterior. Para testar as cenas editáveis e os recursos novos, use o editor ou uma distribuição exportada. A ilha continua como laboratório de regressão.

## Localizar as ferramentas

| Região | Uso |
|---|---|
| Topo | Projeto, Cena, Editar, Salvar, Testar, Distribuir e Inspeção. |
| Esquerda | Objetos e hierarquia da cena. |
| Objeto | Transformação, componentes, material, física, prefab e comportamento da seleção. |
| Cena | Nome e arquivo da cena atual. |
| Ambiente | Luz, terreno, água e ambiente. |
| Jogador | Spawn, personagem e animações. |
| Áudio | Sons de ações e fontes. |
| Interface | Tema, HUD, menus e inventário. |
| Projeto / Recursos | Pastas, busca, filtros, miniaturas e detalhes das dependências. |
| Mensagens | Falhas de operações e caminhos/propriedades que precisam de correção. |

A visão 3D usa navegação inspirada no Blender: botão do meio orbita; Shift + botão do meio desloca; scroll aproxima/afasta. **F** enquadra a seleção, **Home** enquadra a cena. **M/R/E** escolhem mover/girar/escala. **Ctrl+Z/Ctrl+Y** desfaz/refaz. Os atalhos respeitam campos de texto e gestos ativos.

Na biblioteca, selecione uma cena para consultar seus modelos, PNGs, personagem e WAVs. Dependências repetidas pelo mesmo caminho/tipo contam uma vez; cada propriedade de origem permanece indicada. Recursos ausentes não são apagados. Para referências locais da cena aberta, **Selecionar** leva ao objeto correspondente. Ainda não há relocalização automática de arquivos.

**Inspeção / F7** abre medições de quadros, recursos e física. **F3** no jogo mostra colisões 3D e gatilhos. Há captura limitada de amostras, pausa/limpeza e exportação CSV. [Guia de desempenho](desempenho.md), [projeto com 2.000 instâncias](../assets/performance-demo/Projeto.engine.json). A estimativa de buffers gráficos não é VRAM total.

## Criar, editar e salvar

Use **Novo projeto**, escolha nome/local e comece pela cena inicial. Importe GLB estático, personagem GLB autocontido, PNG ou WAV conforme a aba. Arraste um modelo da biblioteca à visão 3D; configure seus componentes no inspetor. A interface e os materiais distinguem o recurso compartilhado dos ajustes de instância.

**Salvar cena** grava os dados de autoria. **Salvar como** em outro arquivo faz uma cópia portátil dos recursos de execução, incluindo personagem, texturas e áudio. Referências de autoria Blender/prefab e destinos de outras cenas continuam referências: copiar uma cena não clona o grafo completo do projeto. Para distribuir todas as áreas conectadas, use Exportar.

A recuperação automática é uma cópia de trabalho separada. Conflitos com alterações externas interrompem a gravação e preservam os dados para conferência. Copie a pasta da demonstração antes de usá-la como base pessoal.

## Exportar

1. Use **Distribuir** na barra superior. Na aba Jogo, confira título/versão e selecione um ícone PNG quadrado, se desejar.
2. Na aba Compilação, confira a origem da engine e Release/Debug. **Compilar e gerar jogo** configura/compila o runtime C++ e exporta; **Gerar com runtime atual** reutiliza um binário validado.
3. Escolha uma pasta **nova**. Acompanhe a aba Progresso / Log; é possível cancelar. O editor verifica as áreas conectadas, recursos e contrato do runtime, preservando a versão anterior em caso de falha.
4. Abra o executável do pacote e mova a pasta completa para testar a independência do projeto original.

O compilador é necessário somente na máquina de desenvolvimento. [Guia completo de compilação/distribuição](distribuicao.md), incluindo instalação inicial de ferramentas, logs e diferenças entre compilar o runtime e recompilar o próprio editor. O [script de desenvolvimento](../scripts/build.ps1) continua disponível para preparar/publicar o conjunto de executáveis da engine.

Partidas distribuídas ficam em `%LOCALAPPDATA%/FirstEngine/Games/<identidade>/Saves`; os testes do editor têm biblioteca separada no perfil de preferências. Até 128 partidas podem ser criadas normalmente. Arquivos excedentes restaurados externamente continuam listáveis/excluíveis, com limite de consulta de 20 mil entradas. Bibliotecas com mais de 16 arquivos são consultadas em segundo plano; carregar sempre faz a validação completa, mesmo que os metadados estejam em cache.

Falhas de inicialização do runtime aparecem em uma mensagem do Windows e em `%LOCALAPPDATA%/FirstEngine/Logs/erro-runtime.txt`, quando a pasta permite escrita. O último diagnóstico substitui o anterior. Ensaios de smoke não abrem a mensagem modal.

## Verificar e atualizar um projeto

Use **Projeto → Verificar projeto / Compatibilidade** para conferir os arquivos em disco, referências, recursos e runtime/licenças. **Verificar agora** trabalha em segundo plano; o relatório TXT identifica arquivo e motivo. Salve as edições antes de usar **Criar cópia atualizada** para uma pasta nova, fora da original. A cópia preserva a identidade das partidas e precisa ser aberta manualmente para conferência. [Guia de atualização e recuperação](atualizacao-e-recuperacao.md).

## Orientar-se no editor

A viewport ocupa a área principal à esquerda. A faixa vertical junto à cena permite mover, girar e redimensionar a seleção. Passe o mouse pelos ícones para ver seus nomes e atalhos. A orientação dos eixos, o menu de vistas e os controles de precisão ficam no cabeçalho da viewport.

À direita, selecione um objeto na hierarquia superior para editá-lo em **Propriedades**, logo abaixo. Arraste a divisória horizontal entre os dois para dar mais espaço à lista ou ao inspetor. Recursos e mensagens ficam abaixo da viewport. Use **Interface → Restaurar layout padrão** para recuperar as proporções iniciais.

### Ajustar valores numéricos

Arraste o controle para experimentar um valor. Para digitar, use **Ctrl + clique** sobre o número ou clique nele com o **botão direito**, digite o valor e pressione **Enter**. Use **−** e **+** para diminuir ou aumentar um passo. Em campos de posição, rotação e escala, cada eixo tem seus próprios botões. Os limites de cada propriedade também valem para a digitação.

## Conferir um material na cena

Abra o [projeto Oficina de materiais](../assets/material-demo/Projeto.engine.json). Selecione **Amostra gravada** na hierarquia e abra **Propriedades → Materiais → Previa da superficie**. Clique em **Enquadrar objeto** para ver o detalhe com a iluminação da cena. O bloco ao lado usa os mesmos valores escalares e permite comparar o relevo.

No seletor de canal escolha **Normal** para um PNG tangente +Y ou **ORM** para um PNG com oclusão no vermelho, rugosidade no verde e metalicidade no azul. Use **Importar textura PNG**. Os três canais de textura compartilham a repetição UV. Os controles de rugosidade e metalicidade multiplicam os respectivos canais do ORM. **Remover textura** atua no canal selecionado. Use **Salvar**, **Testar** e **Distribuir** para conferir a edição no jogo.

## Reparar um arquivo movido

1. Abra **Projeto → Gestao e reparo de recursos**. Se o projeto deixou de abrir depois que um arquivo foi movido, use **Reparar recursos de um projeto...** na tela inicial e escolha o arquivo `.engine.json`.
2. Marque **Somente ausentes**. A lista mostra o arquivo e o documento que o utiliza. Selecione uma linha e confira **Usado por**. Para consultar um arquivo presente, também é possível selecioná-lo no navegador de recursos e clicar em **Ver usos / reparar**.
3. Clique em **Localizar arquivo...** e escolha o GLB, PNG ou WAV. Confira o caminho, a miniatura do PNG ou os dados do modelo, personagem ou som. Um arquivo escolhido fora do projeto será copiado para **Assets/Reparos** ao aplicar. Para restaurar um modelo registrado na biblioteca, selecione a linha da biblioteca e aponte para uma cópia do modelo original.
4. Marque os vínculos que deseja corrigir e clique em **Aplicar reparo**. Um material compartilhado representa um vínculo e pode afetar vários objetos listados. Para corrigir outra cena, selecione a linha dela separadamente. Use **Fechar** ou **Esc** para descartar uma escolha antes de aplicar.

Na cena em edição, salve as alterações pendentes antes de reparar. O reparo entra no histórico de **Desfazer/Refazer** e é gravado com **Salvar**. Nos outros documentos, ou pela tela inicial, **Aplicar reparo** grava imediatamente. Se o arquivo mudou depois da consulta, clique em **Atualizar** e reveja a seleção. Depois de reparar as ausências, reabra a cena e use **Testar** para conferir o resultado.

Arquivos de origem `.blender.json` aparecem para consulta. Faça o reparo na cópia editável `.scene.json` ou exporte a origem novamente pelo Blender.

## Validação integrada e próxima fase

A T27 acrescenta um [ensaio completo e kit portátil](validacao-integrada.md). Use o ZIP para testar a demonstração em outra instalação e registrar resultado; os ensaios locais não consolidam 1.0. A Etapa F está em andamento no [plano](tarefas.md).

## Referências e limites

- [Formatos e compatibilidade atuais](compatibilidade.md).
- [Guia detalhado por funcionalidade](editor.md).
- [Demonstração integrada e roteiro de validação](../assets/engine-demo/README.md).
- [Consolidação da revisão](consolidacao-pre-etapa-e.md).
- [Planejamento e estados das tarefas](tarefas.md).

A base tem sombras do sol, materiais com PNG e parâmetros escalares, terreno de alturas, áudio WAV PCM16 e personagens humanoides GLB com clips compatíveis. Sombras pontuais, mundos contínuos, scripts arbitrários, relocalização automática/migração de conteúdo arbitrário e edição volumétrica de cavernas não integram esta versão. A matriz acima não substitui testes em outra máquina Windows, Blender real ou avaliação humana de animação e áudio.
