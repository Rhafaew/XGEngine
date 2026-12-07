# Refinamento do áudio integrado — T23 / 0.46.1

Solicitado pelo usuário antes da Etapa E em 19/11/2026. A T23 continua responsável pelo ajuste da entrega integrada; T24 não foi iniciada.

## Diagnóstico e correção

| Problema encontrado | Correção |
|---|---|
| Passos de teste eram ruídos/tons sintetizados e repetiam sempre o mesmo impacto. | Gravações individuais de sola sobre areia/grama, pedra e madeira. Pequena variação determinística de ganho e reprodução; agachamento usa 55% do ganho normal. |
| Disparo por distância usava uma passada de 0,8/1,25 m independente do clipe visual. | Cada clipe é analisado ao carregar o personagem. A descida de cada pé para a região baixa da trajetória gera marcadores; o mesmo relógio e ritmo da pose atravessam esses marcadores. IK e giros não criam contatos adicionais. Personagens procedurais conservam a alternativa por distância. |
| Efeitos com silêncio de entrada poderiam atrasar o impacto mesmo com um evento correto. | Recortes deixam o ataque dos efeitos aproximadamente 3–4,4 ms após o início, com fades curtos. |
| Ações e ambientes tinham ganhos altos e pouco diferenciados. | Ganhos de passos 0,25–0,30 em vez de 0,60; salto 0,12; pouso 0,35; água 0,20–0,25. Master da demonstração 0,65. Pássaros 0,24 e água ambiente 0,28 em vez de 0,45. |
| Pássaros sintéticos repetiam a cada 0,9 s; ambientes duravam somente 3,6/4 s. | Gravações de campo, ciclos de 28,5 s com crossfade de 1,5 s. O ambiente aquático é de um pequeno curso d'água, provisório para a margem da demonstração. |
| Regenerar a demonstração restauraria os efeitos antigos. | O gerador integrado passa a copiar a biblioteca gravada e preservar os novos ganhos em Praia e Floresta. A paisagem histórica T18 conserva seus arquivos originais de teste. |

Os marcadores são uma estimativa de contato a partir do movimento do pé, antes do IK, e não sensores físicos individuais de sola. Clipes com animação inadequada para locomoção ainda exigem ajuste de autoria. Não foi alterada a velocidade do personagem nem o formato das cenas/saves.

## Recursos e distribuição

[Biblioteca gravada e preparação](../assets/audio-natural/README.md), [autores/licenças](../assets/audio-natural/CREDITS.md) e [hashes/cortes/níveis](../assets/audio-natural/manifest.json). Fontes primárias: [Fantozzi](https://opengameart.org/content/fantozzis-footsteps-grasssand-stone), [TinyWorlds](https://opengameart.org/content/different-steps-on-wood-stone-leaves-gravel-and-mud), [Peludo](https://opengameart.org/content/water-splash-and-sand-footsteps) e [Thimras](https://opengameart.org/content/park-ambiences), publicadas sob CC0. A referência [itch.io de Peludo](https://rnan.itch.io) foi preservada.

O runtime agora distribui seis documentos de licença, incluindo os créditos de áudio, conferidos por hash no contrato. A biblioteca é WAV PCM16; o jogo distribuído não depende de Python, numpy, soundfile ou dos downloads originais. O ID do projeto integrado foi preservado, mantendo a biblioteca de partidas existente.

## Validação

**955 verificações em 39 grupos aprovadas**, incluindo 178 fluxos gráficos, 47 verificações de áudio e 26 de personagem na GPU. Suíte completa em **94,05 s**. A integração com dispositivo real consumiu PCM em silêncio e verificou pausa/retomada.

Editor e runtime publicados em **0.46.1**, com hashes iguais aos binários compilados e seis documentos de licença no contrato. Editor publicado em modo de teste por 240 quadros, ilha anterior por 12 e pacote exportado para uma pasta externa Unicode por 240: todos encerraram com código 0. O pacote foi conferido com créditos/hashes de licença. Evidências locais em `.cache/audio-refinement-0461/ctest.log`, `targeted.log`, `publish.log` e `smoke-summary.log`.

Dez regressões acrescentadas: seis de áudio e quatro de personagem. Cobrem contatos de ambos os pés em 30/60/144 FPS, caminhada/corrida/agachamento, fase baixa antes do IK, ritmo configurável, curvas, repouso/salto/natação/prévia, substituição da cadência por distância, bloqueio/teleporte/pouso sem duplicação, taxa de vozes audíveis/virtuais, hashes/ataques/picos/emendas dos WAVs e referências/volumes nas duas áreas.

Não houve avaliação auditiva humana do resultado por este agente. Testes de sinal, cadência e dispositivo não substituem ouvir os sons no equipamento do usuário. A T23 permanece **Aguardando validação** após a entrega.

## Como experimentar

Feche uma instância antiga do editor e abra o Editor atualizado. Use **Demonstração integrada → F5**. Caminhe e corra em linha reta e fazendo curvas; agache com Ctrl esquerdo, pare contra um obstáculo, pule e entre/saia da água. Confira o sincronismo visual, o volume relativo e a repetição do ambiente nas duas áreas. O volume geral continua ajustável na pausa; partidas existentes preservam o volume salvo.

Próximas três tarefas, após validação e orientação do usuário: **T24 — Compilação e distribuição pela interface**, **T25 — Desempenho e ferramentas de inspeção**, **T26 — Compatibilidade, robustez e documentação**.
