# Matriz de compatibilidade — 0.50.0

Esta é a referência atual. Descrições antigas do [guia por entregas](editor.md) identificam a versão em que cada função surgiu.

A T26 acrescentou validação e atualização **em cópia**, com os originais preservados. A F5-T01 está adicionando telas autorais e elementos configuráveis em cenas v19; o aceite ainda está pendente. O runtime exige contrato com versão exata **0.50.0** e declaração de cena máxima v19; compilações privadas anteriores precisam ser recompiladas antes da distribuição. [Verificação, conversão e recuperação](atualizacao-e-recuperacao.md). A inspeção/CSV continua temporária, sem novo formato obrigatório do jogo.

| Dado | Leitura suportada | Gravação atual / política |
|---|---|---|
| Cena e prefab | JSON v1–v19 | Menor versão necessária para os componentes; v19 com telas autorais, v18 com layouts visuais legados do HUD/menu/inventário, v17 com mapas normal/ORM e v16 com interface. Versão original deve ser um inteiro no intervalo. Sem conversão de versões futuras. |
| Projeto | JSON v1–v2 | v2 com identidade/mapa lógico; v1 permanece legível. Projetos novos recebem identidade explícita. |
| Progresso de projeto | JSON v1 | 16 slots, até 64 áreas, arquivo de até 16 MiB. Conteúdo/identidade incompatível é recusado; original preservado. |
| Partida da ilha experimental | Formato textual v1–v4 | Grava v4; separado do progresso de projetos. |
| Biblioteca de modelos | JSON v1 | IDs por conteúdo e integridade dos recursos; até 10 mil modelos registrados. |
| Recuperação, recentes e janela | JSON v1 | Dados internos do editor; falha de leitura gera diagnóstico/padrão conforme o fluxo, preservando o original até gravação explícita daquele estado. |
| Layout | JSON v1–v3 | Grava v3. Ao abrir preferências anteriores, a antiga largura da hierarquia fornece a altura inicial do Outliner. As divisórias são limitadas ao espaço disponível na janela. |
| Contrato do runtime | JSON v1 | Versão exata da engine, configuração, limites de formatos, SHA-256 e hashes de seis licenças obrigatórias. Ausente/diferente impede exportar/iniciar o pacote. |
| Configuração de compilação e runtime ativo | JSON v1 próprios | Dados locais em `.engine/`; origem do código, Release/Debug, ícone relativo e referência contida nas versões privadas. Não altera o formato de cenas/projeto/progresso. |

## Cenas: versão mínima por recurso

| Versão | Acréscimo |
|---|---|
| v1–v2 | Compatibilidade com cenas iniciais e transformações. |
| v3 | Componentes básicos. |
| v4 | Vínculos de prefab. |
| v5 | Materiais. |
| v6 | Luz e configuração de iluminação. |
| v7 | Personagem e animações. |
| v8 | Formas de colisão além da caixa mundial. |
| v9 | Corpos físicos, sensores e filtros. |
| v10 | Terreno editável. |
| v11 | Água configurável. |
| v12 | Áudio e superfícies sonoras. |
| v13 | Comportamentos/eventos. |
| v14 | Transições e pontos de entrada. |
| v15 | Coletáveis. |
| v16 | Interface configurável. |
| v17 | Mapas PNG normal e ORM em materiais e ajustes locais. |

## Recursos

| Recurso | Contrato |
|---|---|
| GLB estático | glTF 2.0, recursos embutidos, sem skin; até 64 MiB. O renderizador confere malhas/limites. |
| Personagem GLB | Autocontido; humanoide com skin/clips TRS compatíveis; até 32 MiB. Estados/ritmos configurados na cena; ver [T13](editor.md#t13--personagens-e-animações-como-recursos). |
| PNG | Até 16 MiB, dimensões 1–4096 por eixo; cabeçalho e decodificação validados. |
| WAV | PCM16 mono/estéreo, 8–96 kHz, até 30 segundos/16 MiB. Banco de até 32 clips distintos/64 MiB PCM por cena. |
| Fontes sonoras | Até 64 objetos-fonte por cena. Mixer: até 128 vozes lógicas, com até 32 mixadas por prioridade de audibilidade; loops virtuais conservam cursor e ID. |

Caminhos de recursos, localização do executável e argumentos do Windows usam conversão nativa Unicode. PNG/GLB/personagem são carregados por callbacks comuns de leitura. Isso não amplia automaticamente limites de caminho do Windows ou de outros programas, nem significa suporte a qualquer FBX/GLB produzido por terceiros.

Salvar como e exportar compartilham o coletor de recursos. O pacote remove referências de autoria e inclui as cenas conectadas ativas; o salvamento de cena mantém seus vínculos de autoria. Conteúdo ausente ou inválido é diagnosticado, sem relocalização silenciosa.

O manifesto do runtime verifica compatibilidade e integridade do conjunto; não constitui assinatura digital ou prova de autoria. Substituir executável/licenças exige recompilar/publicar o conjunto correspondente. Na versão atual, usar exatamente a mesma versão da engine é intencional; não há ABI estável entre releases nem carregamento de plugins C++ externos. A T26 permite converter os dados conhecidos em cópia, preservando a identidade, e exige recompilar o runtime correspondente.

## Progresso e migração

A biblioteca usa a identidade do projeto. Renomear o título não muda projetos novos; projetos v1 usam identidade derivada, com as limitações documentadas na T22. Mudanças de conteúdo podem invalidar saves. Apenas a apresentação da interface é excluída da assinatura de mundo. Não há migração automática de progresso entre conteúdos diferentes, e os arquivos incompatíveis podem ser excluídos somente por decisão do usuário.

A validação de carregamento é completa. A listagem lê somente metadados e usa cache por tamanho/data/revisão do contexto; um item listável ainda pode apresentar falha ao carregar estado interno corrompido. Nesse caso, sessão atual e arquivo são preservados.

Na T24, a personalização do executável atualiza seu SHA-256 no contrato antes de validar/publicar o pacote. Ícones de distribuição são copiados como PNG em `Data/game-icon.png` e embutidos nos recursos Windows; o destino não depende do original. [Fluxo e limites](distribuicao.md).

## Validação de documentos e atualização

A leitura recusa propriedades duplicadas, texto nulo, profundidade acima de 128 níveis e campos sem representação no gravador atual. Campos opcionais/defaults conhecidos continuam compatíveis. Não reinterpretamos versões futuras reduzindo o número da versão. Abrir/verificar não grava; salvar usa a representação mínima atual para os componentes.

A atualização em cópia converte cenas antigas para essa representação e explicita a identidade de manifestos v1 em v2, preservando a biblioteca de partidas. Não migra alterações arbitrárias de conteúdo/progresso, dados desconhecidos, saves da ilha ou formatos futuros. Caches e runtimes privados não acompanham a cópia. [Procedimento e limites](atualizacao-e-recuperacao.md).
