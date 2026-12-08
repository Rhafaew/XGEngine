# ADR F6-T03 — Backend gráfico e viewports iniciais

- **Estado:** Concluída; usuário aprovou ao avançar para a próxima tarefa.
- **Data:** 07/12/2026.
- **Contexto:** iniciar a camada de visualização do editor novo, sem herdar a renderização nem o conteúdo do jogo-base. Nesta etapa, o editor precisa de um workspace acoplável, viewport 3D de navegação e canvas 2D redimensionáveis.

## Decisão

Adotar SDL3 GPU (`SDL_GPU`) como ponto de partida do backend gráfico. SDL_GPU oferece seleção de driver e abstrai backends como Direct3D 12, Vulkan e Metal; o projeto usa o backend SDL_GPU mantido oficialmente pelo Dear ImGui. A dependência Dear ImGui está fixada em um commit explícito da branch docking para garantir as APIs de dockspace requeridas pelo layout. Versões e hashes estão fixados em `engine-next/CMakeLists.txt`.

O editor inicial tem um dockspace com painéis Projeto, Mundo, Propriedades e Console, e duas abas centrais:

- **Visão 3D:** câmera orbital com MMB, pan com Shift+MMB e zoom com scroll; grade no plano XZ, eixos coloridos e câmera em estado próprio do editor.
- **Editor 2D:** canvas de referência 1280×720 com grade, pan por MMB e zoom pelo scroll, redimensionado conforme a área disponível.

A tela inicia sem entidades obrigatórias. Grid, eixos, canvas de referência e câmeras de edição são overlays/estado do editor e não são gravados no documento do mundo.

## Evidência

- Build Release do alvo `nova_editor` e dos dois executáveis de teste.
- `ctest --test-dir build-next --output-on-failure`: **2/2 testes passaram** (projeto vazio e contrato do documento de mundo).
- Smoke gráfico de 12 quadros no driver automático: aprovado.
- Smoke gráfico de 3 quadros forçando `direct3d12`: aprovado.
- Smoke gráfico de 3 quadros forçando `vulkan`: aprovado.
- Uma inspeção visual anterior confirmou workspace acoplável e as duas abas. Na última inspeção, a janela estava atrás de outro aplicativo; por isso não se declara verificação visual final dos ajustes mais recentes.
- `git diff --check`: executado sem erros.

## Limites conhecidos

Esta entrega valida inicialização e apresentação do workspace, não constitui ainda um renderizador de cena 3D. A grade 3D e o canvas 2D são desenhados como overlays do editor via draw list do ImGui. Ainda não há desenho de malhas do mundo, depth buffer para geometria da cena, pipeline de materiais, shaders de usuário, iluminação, sombras ou render graph. Esses recursos pertencem às tarefas seguintes.

SDL_GPU documenta coordenadas de GPU com convenção left-handed; o documento de mundo da T02 usa coordenadas right-handed, Y-up e Z-forward. A integração de geometria deverá estabelecer uma conversão explícita entre espaço do mundo e convenção do backend, em vez de alterar silenciosamente os dados persistidos.

Os drivers D3D12 e Vulkan foram ensaiados nesta máquina Windows. Metal não foi validado nesta plataforma. A escolha permanece uma base pragmática para prototipação e pode ser revista se importadores, render graph, exigências multiplataforma ou desempenho apontarem para outra abstração.

## Consequências

- A camada de aplicação já recebe um backend GPU real e diagnóstico do driver ativo.
- O layout de editor usa docking e mantém estados separados para câmera 3D e tela 2D.
- A T05 poderá ligar a hierarquia e a seleção a um pipeline de geometria sem misturar dados de câmera com entidades do jogo.
- A T06 deverá criar recursos e pipelines de materiais/iluminação; o overlay atual não deve ser estendido como substituto de um renderer de cena.
