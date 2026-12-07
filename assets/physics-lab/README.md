# Laboratório de física — T15

Abra [Projeto.engine.json](Projeto.engine.json) pelo Editor e pressione **F5**.
Use **F3** para mostrar/ocultar o diagnóstico, com corpos ativos e eventos das áreas.
WASD move, Shift corre, Ctrl esquerdo agacha, Espaço pula e C troca a câmera.

- **Azul, à esquerda:** caixa leve de 2 kg, que cai e pode ser empurrada.
- **Marrom, à direita:** caixa de 80 kg, para comparar a resposta ao personagem.
- **Amarela, à esquerda do início:** caixa com restituição 0,8, que quica.
- **Roxa, à direita do início:** usa Camada 4 e interage somente com Mundo/Objetos; o jogador a atravessa.
- **Azul suspensa ao fundo:** gravidade zero; reage a contato/impulso.
- **Pilha ao fundo à direita:** três corpos independentes que entram em repouso.
- **Área de passagem:** volume invisível entre o início e as caixas. Caminhe até ele e saia para ver os eventos de Jogador no diagnóstico.
- **Área da caixa em queda, ao fundo à esquerda:** registra a entrada da caixa amarela; empurre-a para fora para observar a saída.

Na edição, **Visualizar colisões** mostra as áreas em roxo e as formas sólidas em azul.
Selecione um corpo em **Cena** para ajustar **Propriedades → Componentes → Corpo físico**.
Gatilhos e máscaras ficam em **Gatilhos e camadas**, no mesmo inspetor.

Parar o teste ou reiniciá-lo restaura as posições de edição. A simulação é temporária;
não grava progresso físico da partida. A exportação usa essas mesmas configurações.

Os GLBs desta pasta são variantes de cor do cubo procedural criado para a T14,
sem recursos externos. A demonstração não modifica a ilha original nem impõe objetivos.
Veja o [guia da T15](../../docs/editor.md#t15--corpos-físicos-gatilhos-e-camadas-de-colisão).
