# ADR F6-T07 — Graph Scatter determinístico

**Estado:** décima fatia implementada; aguardando validação. T07 continua aberta.

## Decisão

A primeira saída procedural é um ScatterGraph serializado por projeto em `.nova/Procedural/ScatterGraph.json`. A avaliação usa SplitMix64 com seed de 64 bits, para que cada índice produza a mesma posição X/Z e escala sem depender do estado global do gerador aleatório.

O documento de mundo v4 armazena `procedural_graph_id` nas entidades geradas. A operação Regenerar remove somente as entidades com o ID daquele graph e cria novamente sua saída, preservando entidades manuais e de outros graphs. Mundos v2 e v3 continuam sendo lidos e migram referências procedurais vazias.

## Entrega

- Painel Procedural com fluxo inicial ilustrado `Seed / Área → Scatter → Entidades` e parâmetros editáveis.
- Prévia é recalculada e cacheada somente quando os parâmetros mudam.
- Graph schema v2 pode habilitar/desabilitar o nó `Deslocar`; isso liga/desliga a etapa no fluxo e desloca as entidades em X/Z com parâmetros persistidos. Schema v1 migra com o nó desligado.
- Os cartões dos nós podem ser arrastados no canvas e o layout normalizado é salvo no schema v3; schemas v1/v2 carregam posições padrão. A posição visual é excluída da igualdade dos parâmetros de avaliação, portanto arrastar um nó não invalida a prévia procedural.
- O controle `+`/`−` sobre uma conexão insere ou remove o nó Deslocar da cadeia. O schema v4 persiste a topologia como conexões explícitas e valida as duas rotas suportadas; schemas anteriores continuam compatíveis.
- O nó Densidade aplica aceitação Bernoulli determinística por candidato usando a mesma seed; a quantidade final pode ser menor que o número de candidatos, incluindo zero. Seu parâmetro e sua posição são persistidos no schema v5, que enumera a topologia fixa em ordem Scatter → Densidade opcional → Deslocar opcional → Saída; os formatos v1–v4 continuam legíveis.
- A Densidade recebe agora uma máscara espacial 16×16; cada célula guarda intensidade 0–1, multiplicada pela probabilidade global. Arrastar com o botão esquerdo pinta usando o valor do pincel; o direito zera a célula. Máscara, intensidade e topologia são persistidas no schema v6; graphs v1–v5 migram para uma máscara uniforme branca sem mudar o comportamento anterior.
- O pincel ajusta raio de 1–8 células e suavidade de 0–1. O núcleo mantém o algoritmo de pintura radial com interpolação suave na borda e é testável sem UI; o formato não mudou, pois são persistidos os valores finais das células, não a configuração temporária do pincel.
- Durante a geração, a máscara é amostrada bilinearmente entre os centros das células e limitada à borda da grade; a probabilidade local resulta da interpolação multiplicada pela densidade global. Nenhum campo novo é necessário, então o schema permanece v6 e os graphs existentes passam a usar transições suaves automaticamente.
- O operador opcional Poisson rejeita candidatos cuja distância a uma amostra já aceita seja menor que o mínimo configurado em metros. Uma grade espacial esparsa limita as comparações locais; sua ordem na cadeia é após Scatter e antes de Densidade/Deslocar. O schema v7 persiste o mínimo, a posição e a rota; v1–v6 continuam compatíveis.
- Salvar graph persiste parâmetros; Gerar salva o graph e substitui sua saída anterior numa única operação de undo.
- Repetibilidade, limites, persistência, substituição de entidades e compatibilidade de mundos estão cobertos por testes.

## Limites

O canvas permite reposicionar nós e inserir/remover Poisson, Densidade e Deslocar, mas não permite desenhar conexões arbitrárias nem acrescentar outros tipos de nó; a cadeia suportada ainda é fixa. O filtro Poisson é uma rejeição de candidatos aleatórios finitos, não um gerador de amostras ilimitado; espaçamento alto ou poucos candidatos reduzem muito a saída. A máscara interpola bilinearmente, mas permanece em 16×16 células; o pincel tem formato radial fixo, sem camadas ou edição direta em terreno 3D. Não há ruído, execução incremental por regiões, cache serializado, streaming nem geração de terreno. A T07 permanece aberta para operadores e conexões livres e avaliação incremental por regiões.

## Verificação

Build Release, 6/6 testes CTest, smoke gráfico de 12 quadros e `git diff --check` passaram. O teste procedural confirma mínimo de distância entre pares, repetibilidade da amostragem Poisson, roundtrip das oito rotas no schema v7 e migrações de graphs v4/v5/v6; também cobre máscara/amostragem, pincel, limites, layout e substituição preservando entidades manuais. O teste de mundo confirma migração v3→v4 e preservação da referência de graph.
