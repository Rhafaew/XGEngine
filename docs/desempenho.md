# Desempenho e inspeção — T25 / 0.48.0

No editor, abra uma cena e clique em **Inspeção** na barra superior, ou pressione **F7** com a visão 3D ativa. A janela pode ser movida, redimensionada e fechada sem alterar o projeto. O atalho respeita campos de texto e operações modais. Durante Testar, use F8 para pausar/liberar o cursor se quiser operar os controles; F7 também permite acompanhar as medidas enquanto joga.

## Quadros

O histórico mantém os **300 quadros mais recentes**, usando tempo real mesmo nos ensaios com simulação a passo fixo. Pausar captura congela somente as amostras; não pausa o jogo. Limpar amostras permite começar uma nova medição após trocar de cena ou terminar o aquecimento.

- **Média / p95 / máximo:** duração do quadro completo. P95 usa o valor de ordem `ceil(N × 0,95)`; cerca de 95% das amostras ficam até esse tempo. FPS é `1000 / média em ms`.
- **Lógica / editor CPU:** atualização do jogo e construção da interface do editor, sem o trecho de desenho da visão 3D.
- **Desenho / submissão CPU:** preparação/desenho da visão e envio da interface ao renderizador. Inclui sombras e sobreposições. Não é duração medida na GPU.
- **Apresentação / espera:** finalização do quadro; pode incluir sincronização com a GPU, vsync, limitador de FPS e processamento de eventos.

A referência geral é **16,67 ms para 60 FPS**. Com vsync/limitador, parte desse tempo pode ser espera. Um pico durante carregamento não equivale a um custo permanente de desenho. Compare a mesma cena, câmera, resolução e opções, após aquecimento; feche outras cargas pesadas antes de medir. O custo do próprio painel entra no quadro quando está aberto.

O passe principal informa modelos avaliados, visíveis/descartados, malhas e triângulos submetidos. Esses contadores cobrem modelos estáticos da cena, incluindo transformações de corpos dinâmicos; excluem terreno, água, personagem e interface. O passe de sombras tem contador e tempo próprios. Malhas não equivalem necessariamente a chamadas OpenGL totais.

**Descartar modelos fora da câmera** é um controle temporário para comparar a imagem/custo com e sem descarte. Não altera os arquivos do projeto. Sombras continuam avaliando seus próprios oclusores, mesmo fora da câmera principal. O descarte usa limites transformados e funciona com perspectiva, ortografia e hierarquias; não é um sistema de oclusão por paredes ou LOD.

**Salvar CSV** exporta as amostras atuais, em ordem cronológica e milissegundos, com ponto decimal independente da configuração regional. Cancelar não grava. Falhas aparecem na janela. O arquivo contém quadro completo, lógica CPU, submissão CPU e apresentação/espera; não inclui uma medida de GPU.

## Recursos

O painel mostra a memória residente do **processo inteiro**, os modelos/texturas do renderizador ativo, a lista de arquivos, o tempo da última carga concluída e quantos recursos foram enviados ou reutilizados. Em Testar, também mostra a preparação da sessão, PCM de áudio e vozes ativas. A soma de todos os renderizadores inclui a cena de autoria e renderizadores temporários ainda existentes; ela pode ser maior que a cena do jogo em execução.

Buffers CPU e GPU estimada contabilizam os dados de malhas e texturas estáticas carregados. **Não são VRAM total:** excluem overhead/alinhamento do driver, estruturas C++, terreno, água, sombras, personagem e alvos de desenho. A memória residente inclui esses e outros custos do processo, mas também não mede VRAM. RSS/working set pode permanecer elevado por caches do sistema mesmo depois de liberar recursos.

Alterar transformações ou valores de materiais reutiliza recursos cujo caminho e conteúdo não mudaram. Arquivos modificados são identificados por hash, inclusive se conservarem tamanho/data. Recursos deixam o renderizador quando perdem suas referências; não há um cache global de modelos que acumule todas as cenas visitadas. A carga é preparada antes de substituir a cena anterior, preservando-a em caso de falha.

## Física

**Mostrar colisões 3D** desenha contornos: azul para estáticos, laranja para dinâmicos, violeta para sensores e verde para a cápsula do jogador. O desenho respeita as transformações e a ocultação de autoria, limita-se a 256 objetos dentro da visão, mais o terreno. É um diagnóstico visual das formas configuradas, sem expor todas as estruturas internas do Jolt. Uma malha densa ainda pode tornar esse modo caro.

Em Testar, há contagens de corpos/dinâmicos/ativos e tempos da última atualização de física/eventos e animação. Pausas conservam essa última leitura. No jogo distribuído, **F3** habilita colisões e o diagnóstico de gatilhos; **F7** mostra o resumo de desempenho. Esses painéis são ferramentas de desenvolvimento, independentes da interface configurável do projeto.

Para guardar medidas de uma execução sem abrir o painel, o editor e o runtime aceitam `--performance-csv caminho.csv`; funciona também com `--smoke-frames 240`. O arquivo é gravado ao terminar normalmente, com no máximo 300 quadros. Não há captura contínua ilimitada ou rastreamento de cada alocação.

## Cena de referência e comparação

O ensaio reproduzível está em [PerformanceRenderTests.cpp](../tests/PerformanceRenderTests.cpp), alvo `performance_render_tests`. Desenha 2.000 instâncias de uma caixa GLB (um modelo, uma malha, 12 triângulos), grade 50 × 40 com espaçamento de 3 m, janela oculta 1280 × 720, câmera fixa em `(0, 3, 8)` mirando `(0, 1, 0)`, FOV 60°, sem sombras, vsync/limitador desligados. Despreza 20 quadros e mede 90; captura/IO de imagem não entra na medida. Esse ensaio mede submissão CPU, sem simulação física/personagem/interface.

A cena editável correspondente está no [projeto de referência](../assets/performance-demo/Projeto.engine.json). Ela acrescenta um chão e mantém os 2.000 blocos sem colisão para isolar carga visual; não é um teste de milhares de corpos físicos. Não impõe objetivo de jogo. Para gerar outra cópia, use `performance_render_tests.exe --create-project pasta-nova` após compilar os testes.

**Metas locais:** mediana de submissão da referência abaixo de 8 ms, redução de ao menos 20% sobre a base 0.47.0, imagem idêntica ao desativar o descarte e retorno dos contadores de recursos após trocas/destruição. Tempos absolutos não são critérios rígidos dos testes automatizados, para evitar resultados dependentes da carga da máquina. A referência de 60 FPS do quadro completo deve ser conferida também no projeto real.

## Verificação da entrega

Máquina de referência: Windows 11 Pro 10.0.26300, Intel Core i5-9600KF, NVIDIA GeForce RTX 5060, driver 32.0.16.1714 / OpenGL 3.3. Ensaios Release, executados em sequência na mesma máquina.

| Rodada | Base 0.47.0: mediana / p95 CPU (ms) | 0.48.0: mediana / p95 CPU (ms) |
|---|---|---|
| 1 | 9,9089 / 17,3599 | 3,8041 / 5,9656 |
| 2 | 10,1120 / 16,9448 | 3,5664 / 5,3491 |
| 3 | 9,9752 / 17,6517 | 3,4835 / 4,5852 |

A mediana das três medianas caiu de **9,9752 para 3,5664 ms**, redução aproximada de **64,25%**. As duas metas locais foram alcançadas. Dos 2.000 modelos da referência, 572 são submetidos e 1.428 descartados nessa câmera. O resultado combina descarte, uma construção a menos da hierarquia no passe principal e cache de localizações dos uniforms. Não é uma promessa de FPS geral nem uma medição isolada de cada otimização.

**Regressões:** 1.014 verificações em 42 grupos aprovadas, incluindo 187 fluxos gráficos; suíte final em 89,15 s. A T25 acrescenta dez verificações de dados/estatísticas/CSV/frustum, 12 de recursos/renderização/lifecycle, três fluxos de interface e duas do seletor nativo de CSV. Os testes conferem pixels com/sem descarte em perspectiva, ortografia e sombras, invalidação por conteúdo, reutilização/remoção de texturas e liberação em falhas/trocas/destruição. O ensaio de interface passou isolado e na suíte; foi necessário limpar o modal remanescente do teste de encerramento anterior, sem alterar o comportamento do produto.

Capturas e logs estão em [.cache/t25](../.cache/t25), com [testes de dados](../tests/PerformanceTests.cpp), [testes gráficos/recursos](../tests/PerformanceResourcesTests.cpp) e [fluxos de interface](../tests/PerformanceWorkflows.inl). **T25 — Aguardando validação.** Executáveis 0.48.0 publicados, SHA-256/contrato/seis licenças conferidos. A demonstração passou no editor por 240 quadros, na ilha por 12 e no pacote externo Unicode por 240, com ícone e diagnóstico F3; editor/runtime produziram CSVs com 240 amostras válidas. Pacotes rodaram com diretório de trabalho externo e PATH restrito ao Windows.

A referência editável também passou no editor e no runtime exportado por 240 quadros cada, sem alterar o arquivo da cena. Nos últimos 180 quadros, mediana/p95 do quadro completo: **16,6667/16,9232 ms no editor**, **13,3881/13,7598 ms no runtime**. O editor tem limite de 60 FPS e sua visão 3D é menor que a janela do jogo; essas execuções incluem personagem e simulação. Portanto, esses números não devem ser comparados diretamente entre si ou com o ensaio sintético para calcular uma otimização.

Não há GPU timer, contador de VRAM real, instanciamento de malhas na GPU, LOD, oclusão por paredes ou carregamento assíncrono geral nesta entrega. Instalação limpa e outro hardware permanecem para T27; a T26 continua responsável pela revisão de compatibilidade/documentação.
