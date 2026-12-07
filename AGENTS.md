# Acompanhamento das tarefas deste projeto

O usuário solicitou execução sequencial e visibilidade do andamento.

- Antes de implementar melhorias, leia [docs/tarefas.md](docs/tarefas.md), em especial o ponto atual e o protocolo de execução.
- Trabalhe em uma tarefa numerada por vez e anuncie `Executando TXX — Nome da tarefa` antes das alterações.
- Mantenha o estado e o registro dessa tarefa atualizados, preservando os números existentes.
- Depois de implementar e verificar, use o estado **Aguardando validação** até o usuário considerar o resultado satisfatório. Feedback e correções pertencem à mesma tarefa.
- Não inicie automaticamente a próxima tarefa. A aprovação e orientação do usuário para seguir permitem avançar; isso não impede executar autonomamente as edições, correções e testes já autorizados da tarefa atual.
- Ao finalizar uma entrega, informe a tarefa e seu estado, o resultado/validação e as próximas três tarefas da lista.
- Pedidos explícitos do usuário podem mudar a ordem ou o escopo. Registre essas mudanças sem renumerar a lista ou insistir na ordem anterior.
- Uma solicitação apenas de explicação, revisão de planejamento ou documentação não inicia por si uma tarefa de implementação.

## Aprendizados técnicos — trabalhos em segundo plano

- `ComputeSHA256` da raylib devolve um buffer estático compartilhado: use [sha256Words](src/engine/ContentHash.hpp), que copia o resultado sob uma trava comum, inclusive para revisões de arquivos e progresso. Preserve a ordem de palavras/bytes dos identificadores legados ao adaptar chamadas; mudar apenas a formatação do hash também pode mudar a identidade dos saves.
- Geradores de IDs usados pela interface e pelos workers precisam de estado isolado ou sincronizado; [newSceneId](src/engine/SceneDocument.cpp) usa RNG por thread. Pré-validação/renderização com GPU fica na thread da interface; [DistributionBuild](src/editor/DistributionBuild.cpp) é a referência para compilação/cópia assíncrona sem chamadas de GPU.

## Aprendizados técnicos — renderização e inspeção

- Para descarte em perspectiva, use os seis planos homogêneos de [ViewFrustum](src/engine/Performance.hpp) e os limites mundiais do próprio objeto. O teste ortográfico de sombras não serve como substituto direto; preserve oclusores do passe de sombras e compare pixels com/sem descarte em perspectiva e ortografia.
- O cache de [SceneRenderer](src/engine/SceneRenderer.cpp) identifica conteúdo por hash: tamanho/data iguais não garantem arquivo igual após uma reimportação. Prepare candidatos antes de substituir recursos ativos, verifique retorno dos contadores em falhas/trocas/destruição e descreva bytes de buffers como estimativa, nunca como VRAM total.

## Aprendizados técnicos — compatibilidade e persistência

- Use [DocumentJson](src/engine/DocumentJson.hpp) e [atomicWriteText](src/engine/DocumentIO.hpp) nos fluxos de documentos: propriedades JSON duplicadas são ambíguas e temporários com nome fixo podem sobrescrever arquivos alheios. [SceneJsonCoverage](src/engine/SceneJsonCoverage.hpp) verifica campos que seriam descartados; converter um formato não é simplesmente reduzir seu número de versão. Atualização de projeto ocorre em cópia, preservando identidade e originais.
- No driver de fluxos gráficos, só chame `ImGui::ClosePopupToLevel` quando `OpenPopupStack` não estiver vazia; essa API interna pode acessar memória inválida no Release quando usada com pilha vazia. Filtros de teste sem nenhum caso correspondente devem falhar, em vez de produzir um falso sucesso `0/0`.

- Arquivos de recuperação da T06 têm um envelope `recovery`: [RecoveryStore](src/editor/RecoveryStore.cpp) o separa explicitamente antes de chamar o leitor estrito de cenas. Preserve a pasta-base original das referências; não permita metadados de recuperação em cenas comuns para contornar a validação.

## Learnings — validação portátil no Windows

- Teste ferramentas portáteis também no Windows PowerShell 5.1, não apenas no PowerShell 7 do desenvolvimento. Ao iniciar 5.1 de outro host, a descoberta de funções/módulos como `Get-FileHash` pode não estar disponível no ambiente herdado; [Test-GamePackage.ps1](scripts/Test-GamePackage.ps1) usa SHA-256 do .NET diretamente para não depender disso.
- Com `Start-Process -PassThru` e espera temporizada no 5.1, retenha `$process.Handle` antes de `WaitForExit()` e atualize o objeto antes de consultar `ExitCode`; sem isso, o código pode vir nulo apesar do processo ter terminado. Os ensaios em [IntegrationTests.ps1](tests/IntegrationTests.ps1) e no verificador portátil preservam esse padrão; PATH restrito na máquina atual não comprova instalação limpa ou outra GPU.
