# T21 — Coleta entre cenas

Abra [Projeto.engine.json](Projeto.engine.json) pelo editor e pressione **F5**.

1. Mire na relíquia dourada à frente e pressione **E** para coletar.
2. Pressione **Tab**. Há 16 slots: clique no item e depois em outro slot para mover; dois slots ocupados trocam seus itens.
3. **Tab** ou **Esc** fecha o inventário. No editor, outro Esc encerra o teste.
4. Com o item da frente removido, mire na placa do portal e pressione **E** para ir à Floresta. Colete a outra relíquia e use o portal para voltar. O inventário acompanha a viagem e os itens coletados não reaparecem.
5. Explore os recursos no chão nas duas áreas. O alcance parte dos olhos do jogador; aproxime-se e olhe para o item. **C** alterna a câmera.

Não há objetivo, quantidade obrigatória ou vitória. As áreas usam IDs de itens iguais propositalmente, para conferir a independência das cenas. A cor/tipo do ícone é configurável e independente do material 3D. Os modelos simples são recursos próprios da engine, destinados ao teste das mecânicas.

Para criar itens, use **Cena → Criar item coletável**, ou adicione **Coletável** a um modelo existente em **Objeto → Componentes**. O componente também pode estar no pai de um conjunto visual; coletar remove o conjunto inteiro. Não aninhe coletáveis ativos.

Salvar no editor grava a composição da cena. O progresso desta demonstração fica apenas na sessão: Parar/Testar ou Reiniciar restaura os itens. Partidas em disco serão integradas na T22. Sem empilhamento, descarte ou crafting nesta etapa.

Exporte pelo menu **Cena → Exportar jogo**. As duas áreas e seus recursos acompanham o pacote; o jogo exportado usa E/Tab e os mesmos 16 slots.
