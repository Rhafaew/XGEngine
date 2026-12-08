# ADR F6-T05 — Primeira edição de mundo

- **Estado:** implementada; aguardando validação do usuário.
- **Data:** 07/12/2026.
- **Contexto:** conectar o documento persistente da T02 às viewports e painéis do editor, permitindo criar e ajustar conteúdo sem carregar um jogo de demonstração.

## Decisão

`WorldDocument` continua sendo a única fonte de verdade para as entidades. A hierarquia no painel Mundo e os marcadores selecionáveis na viewport referenciam IDs persistentes do documento. A seleção e câmera permanecem estado transitório do editor.

Toda entidade inicia com Transform intrínseco e estado ativo/inativo. O inspetor edita nome, estado ativo, posição, escala e quaternion de rotação. A viewport desenha marcadores com nomes e gizmos X/Y/Z em overlay; o mesmo gizmo oferece modos mover, girar e escala. O painel Mundo cria entidades com nomes e posições iniciais distintas e remove a seleção atual.

Undo/redo armazena snapshots JSON anteriores do documento, com histórico limitado a 100 estados e cada arraste de gizmo/campo tratado como uma edição agrupada. Ctrl+Z desfaz, Ctrl+Y refaz, Delete exclui a entidade selecionada e Ctrl+S grava o mundo. Os atalhos de histórico não interceptam a digitação enquanto um campo de texto está ativo.

## Verificação

- Build Release de `nova_editor` e ferramentas de teste.
- CTest: **3/3** contratos passaram (projeto, assets e documento de mundo).
- `nova_editor.exe --smoke-frames 12`: passou.
- `git diff --check`: sem erros de whitespace.
- Os contratos de documento já cobrem roundtrip de transform, ID persistente, remoção, validação e preservação do arquivo em falha de gravação. A manipulação interativa de gizmo/histórico ainda requer validação manual na interface.

## Limites

- Não existe renderer de malhas ainda. Entidades são apresentadas por marcadores na viewport e seus gizmos são overlays, portanto esta tarefa valida edição/persistência e interação de seleção, não aparência geométrica final.
- O modelo de mundo ainda não tem arquitetura geral de componentes, meshes, hierarquia pai/filho, materiais ou colisão. O inspetor edita apenas os dados existentes: Transform e estado ativo.
- Os modos de girar e escala usam os mesmos eixos de arraste lineares do primeiro gizmo, como ferramenta de fundação; anéis de rotação e alças de escala próprias podem ser refinados depois que malhas e renderer estiverem integrados.
- O histórico é em memória e por documento aberto; fecha/reabre preserva o mundo salvo, mas não mantém pilha de undo.
- Próxima integração: instanciar assets do catálogo e desenhar geometria real; isso depende dos importadores e do renderer.
