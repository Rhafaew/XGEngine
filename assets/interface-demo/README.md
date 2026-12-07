# T23 — Interface de exploração configurável

Abra [Projeto.engine.json](Projeto.engine.json) no editor. Selecione a aba **Interface**, à direita; se a aba estiver fora da faixa, role a barra de categorias.

1. Marque **Prévia do HUD na visão 3D**. Em Tema e acessibilidade, ajuste escala, cores e visibilidade da mira/interação/avisos/água.
2. Em **Elementos do HUD**, selecione um texto ou painel. Altere âncora, deslocamento, dimensões e cor. Textos aceitam `{scene}`, `{used}`, `{capacity}`, `{free}`, `{volume}`, `{camera}` e `{water}`. Confirme campos de texto com Enter ou saindo do campo.
3. **Desenhar antes/depois** altera a sobreposição: coloque painéis antes dos textos que eles devem sustentar. **Adicionar texto/painel** cria elementos; Remover elimina só o elemento selecionado. Ctrl+Z desfaz alterações.
4. Em **Menus e inventário**, altere os títulos, rótulos e ordem das ações com Subir/Descer. As seis ações essenciais permanecem acessíveis; seus rótulos não alteram a função.
5. Salve, feche e reabra o projeto. Use **F5**, **E** para coletar e **C** para trocar câmera; o HUD acompanha os dados. Não há objetivo de coleta. A prévia da edição usa dados ilustrativos, não altera a sessão.
6. **Tab** abre o inventário. Setas selecionam um slot; Enter escolhe um item, setas movem o seletor e outro Enter move ou troca os itens. Mouse continua funcionando. Tab/Esc fecha e cancela o gesto pendente.
7. **F8** abre o menu de partidas no teste. No jogo exportado, **Esc/F8** abre/fecha. Setas/Enter e mouse usam os mesmos botões configurados. Novo jogo e exclusão conservam suas confirmações.
8. Exporte por **Cena → Exportar jogo**. Cada área conserva sua própria interface. Praia usa destaque azul; Floresta usa dourado. Viajar ou carregar aplica a interface da área de destino.

Configuração por cena, formato v16; cenas anteriores usam o padrão. Até 32 textos/painéis, nove âncoras, escala de 0,75 a 1,50, fontes de 12 a 48 e textos de uma linha até 256 bytes. Menus e inventário ajustam sua escala para caber na visão; textos longos recebem reticências. Prefira textos curtos para visões pequenas e teste contraste das cores escolhidas.

Os ícones dos itens e os 16 slots continuam os da T21. Esta entrega não inclui canvas arrastável, imagens/fontes importadas para UI, scripts de interface ou redefinição de teclas. O menu, a confirmação, a lista de saves e a grade têm estrutura fixa, compartilhada por editor/runtime; títulos, tema e ordem/rótulos do menu principal são configuráveis. F3/F4/F6 e mensagens técnicas de falha conservam os painéis de diagnóstico.

Alterar só a configuração de interface não invalida partidas anteriores. Mudanças no mundo/recursos ainda seguem a compatibilidade da T22. Não há salvamento automático ao sair. Recursos próprios copiados da demonstração T22; nenhuma nova dependência ou licença externa.
