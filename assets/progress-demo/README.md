# T22 — Partidas independentes e continuidade

Abra [Projeto.engine.json](Projeto.engine.json) no editor e use **F5**.

1. Colete a relíquia na mira com **E**. Em **Tab**, mova o item para outro slot; Tab/Esc fecha o inventário.
2. Use **E** no portal para ir à Floresta e colete recursos dessa área. O interruptor à esquerda permite mudar a luz. Há uma caixa física em cada área: ela cai e pode ser empurrada.
3. Abra **Partidas (F8)**, ou pressione **F8**. Navegue com setas e Enter ou clique em **Salvar partida**.
4. Encerre o teste, feche/reabra o editor e volte ao mesmo projeto. Inicie F5, abra F8 → **Carregar partida**, selecione o save e pressione Enter. A área, posição/movimento, câmera, slots, itens coletados, luz e caixa física devem retomar.
5. **Novo jogo** pede confirmação e começa uma sessão independente. Salvar essa sessão cria outro arquivo. **Salvar como nova partida** também conserva uma cópia separada; **Salvar partida** atualiza somente o slot ativo.
6. Em **Carregar partida**, selecione um save e use **Delete** ou o botão de exclusão. A confirmação começa em **Cancelar**. Excluir o save ativo preserva a sessão em memória; o próximo Salvar cria outro slot.

No editor, **Esc** volta do menu de partidas e, fora dos menus/inventário, encerra o teste. **F8** também está disponível na barra superior. Os saves de teste ficam no perfil do editor, separados dos saves do jogo distribuído.

Exporte por **Cena → Exportar jogo**. No pacote independente, o menu inicial oferece Continuar, Novo jogo, Salvar, Salvar como nova partida e Carregar. **Esc** abre/fecha o menu de partidas durante o jogo; Tab continua abrindo o inventário. Os saves ficam em `%LOCALAPPDATA%/FirstEngine/Games/<id-do-projeto>/Saves`, fora da pasta da distribuição. Mover o pacote não perde o acesso a eles. Perfis de teste podem usar `--saves-dir caminho` no runtime.

Somente salvamento explícito: fechar não salva automaticamente. Salvar a cena no editor grava autoria, não a partida. Alterações no conteúdo podem tornar os saves anteriores incompatíveis; a lista informa o problema e conserva os arquivos. Saves de outros projetos e da ilha antiga não são misturados. Recursos e nomes lógicos das cenas acompanham a exportação; a identidade do projeto é preservada. Para criar outro jogo independente a partir desta demonstração, crie um projeto novo com identidade própria.

Não há objetivo, vitória, crafting ou quantidade obrigatória de coleta. Sons pontuais e a fase exata das animações não são retomados; loops conservam ligado/desligado e reiniciam do começo. O mundo usa os terrenos e recursos editados no projeto, sem gravar cópias de modelos/texturas dentro de cada save.
