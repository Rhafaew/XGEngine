# ADR F6-T01 — Fronteira limpa e tecnologias iniciais

**Estado:** aceita para o protótipo de fundação; decisões de renderização e mundo permanecem abertas.  
**Data:** 07/12/2026.

## Contexto

A aplicação antiga tem dependências de gameplay e apresenta menu/sistemas do jogo de exploração. A nova Engine deve começar sem projeto ou conteúdo de jogo embutido. T01 precisa provar uma fronteira independente e a abertura de um projeto vazio, sem antecipar decisões que serão avaliadas nas tarefas próprias.

## Decisões

1. `engine-next/` tem seu próprio `CMakeLists.txt`, fontes, testes e saída `build-next/`. Ele não inclui o CMake da raiz e não referencia `src/`, `scenes/`, `assets/`, `sandbox_support` ou `src/game`.
2. SDL3 3.4.22 fornece janela, eventos, entrada e uma apresentação 2D temporária para o shell. Dear ImGui 1.93.1 fornece os controles iniciais. As versões são fixas por URL de release e SHA-256, sem branch móvel.
3. A apresentação SDL é provisória e serve somente para testar inicialização/fechamento e a interface de início. A escolha do backend da Engine, render graph, APIs gráficas e layout dockable permanece aberta para protótipos na F6-T03.
4. O contrato temporário do projeto consiste em `Nova.project` e `Worlds/Main.world`, ambos versionados e sem entidades. Não inclui cena de exemplo, gameplay, personagem, inventário, HUD ou objetivo. O formato será substituído/ampliado pela serialização da F6-T02.
5. Física, scripting, ECS/modelo de mundo, sistema de assets e formatos de autoria não são decididos nesta tarefa. Cada escolha deve vir com critério mensurável e teste de integração antes de adotar.

## Por que esta escolha

SDL3 separa a janela e entrada do renderizador final e tem integração CMake própria. Dear ImGui permite construir rapidamente painéis de ferramenta sem incorporar UI de jogo. Essa dupla é adequada para verificar o bootstrap, não é declaração de que essa será toda a arquitetura final. As dependências mantêm seus próprios avisos/licenças nos pacotes de origem: SDL sob zlib e Dear ImGui sob MIT; a distribuição deverá incluir os avisos aplicáveis.

## Critérios de saída

- Configurar e compilar `engine-next` sem ler o `CMakeLists.txt` legado.
- Criar e reabrir um projeto vazio por API/CLI e validar que o mundo tem zero entidades.
- Rejeitar documento de mundo com conteúdo inesperado nesta etapa inicial.
- Abrir/fechar o shell gráfico em smoke run.
- Não incluir dados ou sistemas específicos do protótipo.

## Limitações conhecidas

- O documento de mundo atual é um contrato de bootstrap estrito, não o serializador final.
- O shell ainda não tem viewports 3D/2D, docking, hierarquia de objetos nem runtime de jogo.
- Smoke run de driver dummy confirma ciclo da aplicação, não qualidade visual na GPU do usuário.

## Referências

- [SDL 3.4.22 — release oficial e checksum](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22)
- [Dear ImGui 1.93.1 — release oficial](https://github.com/ocornut/imgui/releases/tag/v1.93.1)
- [Dear ImGui Docking](https://github.com/ocornut/imgui/wiki/Docking)
- Licenças contidas nos arquivos de release SDL e Dear ImGui; ver também `engine-next/CMakeLists.txt` para versões e hashes fixos.
