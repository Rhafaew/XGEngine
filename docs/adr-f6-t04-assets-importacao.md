# ADR F6-T04 — Catálogo de assets e importação local

- **Estado:** concluída; usuário avançou para a tarefa seguinte.
- **Data:** 07/12/2026.
- **Contexto:** projetos vazios precisam de uma biblioteca própria de arquivos, com referências que continuem válidas ao mover o projeto para outra pasta. O pipeline de importação tipada e a renderização dos recursos serão construídos em etapas posteriores.

## Decisão

Cada projeto contém `Assets/` para os arquivos gerenciados pela Engine e `.nova/AssetCatalog.json` para os metadados. Cada asset recebe um GUID aleatório v4 persistente e registra caminho relativo, tipo reconhecido por extensão, tamanho em bytes e fingerprint FNV-1a de 64 bits. O catálogo usa JSON versão 1 e gravação temporária com preservação da cópia anterior. O fingerprint serve para detectar alteração acidental/local; não é hash criptográfico nem substitui identificadores.

Na aba **Assets** do workspace o usuário pode colar o caminho de um arquivo, importar uma cópia para o projeto, pesquisar pelo caminho/nome ou tipo, consultar GUID e estado e reimportar um asset selecionado mantendo o GUID. Arquivos com nomes iguais recebem sufixos em vez de sobrescrever silenciosamente outro recurso. A lista informa quando a cópia está ausente ou difere do fingerprint registrado. Miniaturas atuais são ícones de categoria gerados no painel, não imagens de pré-visualização extraídas do asset.

Tipos identificados por extensão nesta fase:

- Modelo 3D: `.glb`, `.gltf`, `.obj`, `.fbx`.
- Textura: `.png`, `.jpg`, `.jpeg`, `.bmp`, `.tga`.
- Áudio: `.wav`, `.ogg`, `.mp3`, `.flac`.
- Shader: `.vert`, `.frag`, `.glsl`, `.hlsl`, `.shader`.
- Script: `.lua`, `.cpp`, `.h`, `.hpp`.
- Outros: classificação genérica `Arquivo`.

## Evidência

- Build Release de `nova_editor`, `nova_project_tests`, `nova_asset_tests` e `nova_world_tests`.
- CTest: **3/3** passaram — projeto vazio, contrato do catálogo de assets e documento de mundo.
- `nova_editor.exe --smoke-frames 12`: passou.
- `git diff --check`: sem erros de whitespace. Permanecem apenas avisos de normalização CRLF em arquivos preexistentes do projeto raiz.
- O teste de catálogo cobre cópia/importação, GUID persistente após reabertura, nomes duplicados, reimportação sem trocar GUID, alteração da cópia local e rejeição de caminho `..` que sairia do projeto.

## Limites e consequências

- Importar nesta etapa copia e registra arquivos, mas ainda não decodifica, valida profundamente nem produz thumbnails do conteúdo de GLB/gltf/OBJ/FBX, imagens ou áudio. Um arquivo com extensão `.glb` aparece como Modelo 3D, mas ainda não pode ser instanciado/renderizado; o importador será ligado ao editor de mundo na T05 e ao renderer nas tarefas seguintes.
- Reimportação recebe um novo caminho de origem colado no campo. O caminho original não fica persistido no projeto para preservar portabilidade; se o projeto foi movido, a cópia interna e suas referências continuam válidas.
- O reconhecimento por extensão não é validação de formato. A próxima camada de importadores deve validar cabeçalhos, versões, dependências externas e conteúdo malformado com erros recuperáveis.
- A pasta `.nova/` contém estado da Engine que deve acompanhar o projeto; cache derivável de importação e thumbnails completos podem ser separados em uma evolução futura.
- Caminhos catalogados absolutos e `..` são rejeitados, prevenindo referências diretas fora do projeto. A implementação ainda não segue resolução contra symlinks internos criados manualmente por terceiros.
