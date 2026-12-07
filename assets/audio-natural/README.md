# Sons gravados da demonstração integrada

Biblioteca preparada para a demonstração 0.46.1. Todos os originais abaixo foram publicados como **CC0 1.0**, conferidos nas páginas dos autores em 19/11/2026. A engine usa apenas WAV PCM16; não precisa de Python nem dos arquivos originais para executar ou exportar.

## Autores e fontes

- **Fantozzi**, passos individuais de areia/grama e pedra, disponibilizados por **qubodup**: [Fantozzi's Footsteps (Grass/Sand & Stone)](https://opengameart.org/content/fantozzis-footsteps-grasssand-stone). Download: `Fantozzi-footsteps.7z`; usados `Fantozzi-SandL2.flac`, `Fantozzi-StoneL2.flac`, `Fantozzi-SandR1.flac` e `Fantozzi-StoneR3.flac`. Derivados: Grama, Pedra, Salto (atrito de saída) e Pouso.
- **TinyWorlds**, [Different steps on wood, stone, leaves, gravel and mud](https://opengameart.org/content/different-steps-on-wood-stone-leaves-gravel-and-mud). Download: `[kdd]DifferentSteps_0.zip`; usado `wood02.ogg`. Derivado: Madeira.
- **Peludo / RNAn**, [Water Splash and sand footsteps](https://opengameart.org/content/water-splash-and-sand-footsteps), [página itch.io solicitada pelo autor](https://rnan.itch.io). Usados `splash1_0.wav` e `splash2_0.wav`. Derivados: PassoAgua, EntradaAgua e Natacao.
- **Thimras**, [Park ambiences](https://opengameart.org/content/park-ambiences). Usados `park_ambience_birds.wav` e `park_ambience_river.wav`, gravações de campo de um parque em Adelaide. Derivados: Passaros e Agua. O som da água é de um pequeno curso d'água, usado como ambiente provisório da margem; não é uma gravação de ondas do mar.

Licença dos originais e derivados de áudio: [CC0 1.0 Universal — texto legal](https://creativecommons.org/publicdomain/zero/1.0/legalcode). A dedicação permite usar, copiar, modificar e distribuir inclusive comercialmente, sem atribuição obrigatória. Mantemos os créditos e o pedido de referência de Peludo. Isso não altera as condições do personagem Mixamo, documentadas separadamente.

## Tratamento e reprodução

- Efeitos de ação: conversão para mono, corte do silêncio inicial, pequenos fades, ajuste de nível com limite de pico e duração curta. Salto é atrito da sola, sem efeito tonal artificial; Pouso e Natacao têm reprodução ligeiramente mais lenta.
- Ambientes: trechos de 30 s a partir de 45 s (pássaros) e 60 s (água), estéreo 48 kHz; sobreposição de 1,5 s com crossfade de potência constante, resultando em loops de 28,5 s. Remoção de componente contínua e ajuste de nível. Os ambientes preservam a variação natural da gravação.
- [manifest.json](manifest.json) registra hashes SHA-256 de todos os originais usados e dos WAVs, cortes, taxas, canais, ganhos e níveis resultantes. Ele documenta a preparação; o runtime verifica os recursos pelo seu próprio fluxo.
- [prepare-demo-audio.py](../../scripts/prepare-demo-audio.py) reproduz o tratamento com Python, numpy e soundfile. Baixe os originais das páginas acima numa pasta, extraia os arquivos em `fantozzi/` e `tinyworlds/`, renomeie os ambientes para `park_birds.wav` e `park_river.wav`, e mantenha os dois arquivos de splash com seus nomes de download. Execute o script passando essa pasta. Os downloads não são automáticos.
- [create-engine-demo.py](../../scripts/create-engine-demo.py) copia os WAVs já preparados para a demonstração, sem rede ou ferramentas extras. Não volta a copiar os efeitos sintéticos da demonstração histórica T18.

Os [créditos independentes do projeto](CREDITS.md) acompanham os pacotes exportados como `Licenses/Demo-audio.md`.
