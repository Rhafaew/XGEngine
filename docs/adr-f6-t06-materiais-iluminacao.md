# ADR F6-T06 — Materiais e iluminação inicial

**Estado:** escopo inicial aprovado pelo usuário ao avançar para F6-T07; as limitações abaixo permanecem registradas para uma futura evolução do renderer.

## Decisão

Materiais são recursos próprios do projeto, identificados por GUID e persistidos em `.nova/Materials.json`. Entidades guardam somente a referência ao material. Cor base, metalicidade, rugosidade e emissão são parâmetros neutros, sem dependência de conteúdo de jogo. Ambiente e luz direcional são configurações por cena, persistidas em um arquivo `.lighting.json` ao lado do documento de mundo.

## Entrega desta fatia

- Painéis acopláveis Materiais e Iluminação, acessíveis pelo menu Visão.
- Criar, renomear, editar e excluir materiais; material em uso não pode ser excluído.
- Atribuir/remover um material no inspetor da entidade; referências sobrevivem ao roundtrip do documento `NovaWorld` v3, com migração de v2.
- Prévia esférica aproximada no editor reage aos parâmetros do material e às cores/intensidades/direção de luz.
- Entidades da viewport são exibidas como esferas de prévia; material e luz alteram a cor e o sombreamento especular. A opção de sombra desenha uma projeção aproximada no plano da grade.
- A API da viewport recebe biblioteca de materiais e iluminação da cena, conectando os dados persistidos ao desenho de prévia.
- Painel Shaders edita e salva HLSL no projeto, compila entradas `VSMain`/`PSMain` por processo sem shell e exibe stdout/stderr e código de saída do compilador.
- DXC gera DXIL e SPIR-V para os dois estágios; os binários ficam em `.nova/ShaderCache/MaterialPreview/`.
- Configurações de luz ambiente/direcional e opção de sombra são salvas por cena com validação de limites.

## Limites conhecidos

A viewport ainda não desenha malhas de cena: as esferas são representações aproximadas de entidades, rasterizadas pela lista de desenho da UI, e **não são o shader final do renderizador**. A sombra projetada usa o plano da grade e não é um mapa de sombra, não acompanha malhas e não representa o sombreamento final do jogo. O HLSL é compilado por DXC externo para DXIL e SPIR-V; requer DXC instalado ou o caminho completo configurado em `NOVA_DXC_PATH`/painel Shaders. Os artefatos compilados ainda não são carregados por pipeline SDL_GPU nem aplicados a materiais/cena. O painel usa as saídas que o backend SDL_GPU reconhece; uma camada de tradução adicional poderá ser necessária para novos backends como Metal ([formatos do SDL_GPU](https://wiki.libsdl.org/SDL3/SDL_GPUShaderFormat), [SDL_shadercross](https://github.com/libsdl-org/SDL_shadercross)). A T06 permanece aberta até a compilação se conectar à renderização real e sombras de cena serem implementadas.

## Verificação

Build Release do `nova_editor` e cinco testes CTest passaram; smoke gráfico de 12 quadros e `git diff --check` passaram. O teste de shader usa DXC 1.10.2611 para compilar vertex/pixel em DXIL/SPIR-V e confirmar diagnóstico HLSL inválido. O teste de materiais verifica persistência/versionamento e rejeição de valores inválidos; o teste de mundo verifica a referência de material e migração v2→v3. A prévia usa os dados carregados no editor, mas a inspeção visual manual ainda é necessária.
