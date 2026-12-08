# ADR F6-T02 — Documento de mundo e identidade de entidades

**Estado:** aceita para a fundação inicial.  
**Data:** 07/12/2026.

## Decisões

- O formato `NovaWorld` começa na versão 2 e usa JSON estrito com versão explícita. Chaves desconhecidas, duplicadas, IDs repetidos, valores não finitos e versões desconhecidas causam erro em vez de serem descartados silenciosamente.
- Cada entidade tem ID inteiro de 64 bits persistente, nome, estado habilitado e um `Transform` intrínseco obrigatório. A lista é ordenada pelo documento e IDs removidos não são reutilizados. Um registry ECS genérico fica para quando os componentes reais e seus ciclos de vida forem definidos; um ECS vazio neste ponto seria abstração sem consumidores.
- O `Transform` armazena posição em metros, quaternion unitário para orientação e escala sem unidade. A base adota sistema destro, Y para cima e Z para frente; quaternion evita guardar orientação em ângulos Euler com singularidades. A interface poderá apresentar ângulos Euler como representação de edição na F6-T05.
- Identidade de mundo e hierarquia/parenting ainda não foram introduzidos; não fingir que existe composição de transformações antes de implementar e testar essa semântica.
- Gravação escreve primeiro um temporário único ao lado do destino e só então o substitui. No Windows a troca usa `MoveFileExW` com replace/write-through. O limite inicial de leitura é 64 MiB.
- Projetos vazios criados em T01 continuam abrindo via compatibilidade estrita para `NovaWorld 1` vazio. Projetos legados não vazios não são importados implicitamente.

## Dependência de serialização

`nlohmann/json` 3.12.0 foi adicionada via release fixa e SHA-256. O parser mantém validação de chaves e esquema no domínio da Engine; a biblioteca não decide o modelo do mundo. Licença MIT.

## Limites e próxima evolução

Ainda não há hierarquia, componentes renderizáveis/físicos, sistema de referências entre documentos, undo/redo nem edição visual do mundo. A F6-T05 usa este documento e adiciona comandos de edição testáveis; a F6-T03 implementa operações matemáticas necessárias para converter o modelo em viewport.

## Referência

- [nlohmann/json 3.12.0 — release, checksum e alterações](https://github.com/nlohmann/json/releases/tag/v3.12.0)
