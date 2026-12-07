# Praia e Floresta — T20

Abra [Projeto.engine.json](./Projeto.engine.json) pelo editor e pressione **F5**.

- Mire na placa à frente e pressione **E** para ir à Floresta. Aguarde o carregamento. Na chegada, mire no portal e pressione **E** para retornar à Praia.
- Cada portal aponta para o componente **Ponto de entrada** da outra cena. Posição e direção da chegada são editáveis; as setas verdes aparecem apenas na edição.
- O interruptor à esquerda controla uma lâmpada própria de cada área. Ative-a, visite a outra cena e volte: o estado permanece durante esta sessão de jogo. Parar/reiniciar restaura as configurações salvas; fechar o programa ainda descarta o progresso temporário.
- Câmera em primeira/terceira pessoa, distância do zoom e volume continuam entre as áreas; a direção horizontal passa a seguir o ponto de entrada. O movimento começa parado na chegada.
- Use **F6** para os eventos e **Esc** para sair do teste. No jogo exportado, Esc abre/fecha a pausa e R, dentro dela, reinicia o percurso na cena inicial.
- **Cena → Exportar jogo** inclui as duas cenas e os recursos utilizados. Mova a pasta inteira para testar fora do projeto.

As duas áreas têm terreno curvo editável e água. São exemplos de transições, sem missões, objetivos ou contadores.

Recursos próprios: [árvores/rochas](../environment/README.md), primitiva de caixa da engine e [som sintetizado da T18](../audio-demo/README.md). O [script de criação](../../scripts/create-travel-demo.py) reconstrói a demonstração. Não há recursos de terceiros novos.
