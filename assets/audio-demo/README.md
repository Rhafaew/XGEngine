# Paisagem sonora — T18

Abra [Projeto.engine.json](./Projeto.engine.json) pelo editor e pressione **F5**.

- Caminhe/corra sobre o terreno: passos de grama/terra.
- Pule e aterrisse; entre na margem e nade: sons próprios de cada ação.
- A fonte de pássaros fica em X=-5/Z=1; a de água em X=17/Z=4. Aproxime/afaste a câmera e gire para comparar distância e canais estéreo. Fones facilitam perceber a direção.
- Selecione as fontes na hierarquia para mover ou alterar arquivo, volume, repetição e alcance. São marcadas em azul no editor; o círculo mostra o alcance da fonte selecionada.
- Em **Propriedades → Áudio**, configure os oito vínculos de ações. Em um objeto com colisão, escolha **Som dos passos nesta colisão** para grama/terra, pedra ou madeira. A superfície sonora do terreno é global nesta versão, independente das cores pintadas.
- Exporte pelo editor. No jogo independente, **F4** abre/fecha o volume; **−/+** ou **←/→** ajustam e **M** silencia/reativa. Os mesmos controles de volume funcionam durante a pausa.

Os dez WAVs de [Sounds/](./Sounds/) são **sons sintetizados provisórios**, criados para verificar as mecânicas; não são gravações realistas nem uma trilha sonora final. Foram gerados pelo [script próprio](../../scripts/create-audio-demo.py), sem samples externos. Podem ser usados e alterados neste projeto, inclusive na distribuição do jogo. Árvores e rochas seguem os [recursos próprios de ambiente](../environment/README.md).

WAV PCM16, mono/estéreo, 8–96 kHz, até 30 segundos e 16 MiB por arquivo. Para áudio ambiente longo, divida em loops curtos por enquanto. Não há streaming de música longa, oclusão por paredes, reverberação, Doppler ou sistema de eventos configuráveis nesta entrega.
