# Contratos do editor na Etapa F

## Seleção e edição

Na hierarquia e na visão 3D, um clique entrega o ID do objeto a `EditorApp::selectObject`. A hierarquia fornece a ordem das linhas visíveis para seleção por intervalo. A visão 3D resolve o objeto sob o cursor e respeita os bloqueios de edição. As duas usam a mesma [ObjectSelection](../src/editor/ObjectSelection.hpp). O último ID selecionado é o ativo. O inspetor consulta a seleção a cada quadro e o manipulador usa os mesmos IDs para calcular o pivô. Selecionar por si só mantém o documento e o histórico intactos.

Para duplicar, excluir, ocultar, mostrar, bloquear e desbloquear, o menu, os botões e os atalhos passam por `EditorApp::objectAction`. A interface filtra foco e gestos e exibe o resultado. [SceneEdits](../src/editor/SceneEdits.cpp) prepara a edição e a seleção resultante, confirma ambas e registra um único passo. Uma recusa ou uma operação sem efeito preserva a cadeia de refazer. Depois de uma nova edição válida, o histórico anterior a ela admite até 64 passos de desfazer.

Os demais comandos e os gestos do inspetor e do manipulador continuam usando o mesmo histórico por meio de `EditorApp::history`. Ao desfazer ou refazer, o renderizador prepara os recursos do documento de destino antes da troca. Se a preparação falhar, o autor pode corrigir a origem e tentar novamente. A seleção é transitória. Ao restaurar um documento, o editor conserva os IDs selecionados que ainda existem.

## Abrir e salvar

[EditorPersistence](../src/editor/EditorPersistence.hpp) lê o manifesto ou a cena para uma estrutura temporária e confere a revisão de origem. Para uma exportação Blender, a estrutura guarda também o destino de autoria e a revisão desse destino. A interface valida os recursos gráficos na thread da janela, depois assume a nova cena e limpa seleção e histórico. Na abertura de um projeto, a cena inicial precisa abrir antes de o manifesto assumir o lugar do projeto atual.

O seletor de arquivos, as decisões sobre alterações pendentes e as mensagens são da interface. `saveDocuments` continua responsável por preparar e publicar cena e manifesto com verificação de revisão. A recuperação utiliza o mesmo documento de autoria.

## Testar e voltar à edição

[EditorSimulation](../src/editor/EditorSimulation.cpp) recebe a cena de autoria por referência constante, o caminho da cena, o projeto opcional, o renderizador para consultar colisões e a pasta de partidas do editor. Ela reúne sessão de jogo, transições e progresso. A simulação se torna ativa após preparar esses serviços. Encerrar libera a sessão e a viagem em andamento. Salvar uma partida durante o teste grava progresso no diretório do jogador de teste. Salvar cena e distribuir usam o documento de autoria.

[EditorPlayControls](../src/editor/EditorPlayControls.cpp) traduz teclado, mouse e perda de foco. O painel, F8 e a perda de foco usam a mesma operação para abrir partidas e pausar o áudio. Cursor, foco, erros e avisos permanecem sob controle da interface. O jogo exportado continua usando diretamente os serviços da camada de jogo.

## Compilação e verificação

O alvo CMake `editor_frontend` contém os painéis e sua coordenação com a engine. O executável do editor e os testes gráficos vinculam essa mesma biblioteca. O executável fornece a janela de produção e o seletor nativo. O teste fornece seu próprio ponto de entrada e um seletor controlado. `editor_tools` reúne as operações reutilizáveis sobre documentos e seleção. O runtime distribuído é compilado independentemente da interface do editor.

Para verificar uma alteração nesses contratos, execute a suíte Release pelo procedimento de compilação do projeto. O grupo de seleção cobre uma restauração recusada com ambas as pilhas preenchidas. O fluxo gráfico T28 seleciona objetos diferentes na visão 3D e na hierarquia, edita pelo inspetor e compara a cena produzida por **Mais → Ocultar** e pelo atalho **H**. O grupo `integrated_lifecycle` cobre reabertura, jogo, progresso e distribuição. [Roteiro de integração](validacao-integrada.md)
