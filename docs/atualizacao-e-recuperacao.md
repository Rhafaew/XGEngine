# Compatibilidade, atualização e recuperação — T26 / 0.49.0

O editor lê cenas/prefabs **v1–v17**, projetos **v1–v2** e progresso **v1**. Os formatos e os limites estão na [matriz de compatibilidade](compatibilidade.md). Abrir/verificar um documento não o converte no disco. Salvar escreve a representação atual dos componentes; o número do formato pode ser menor que 17 quando a cena não usa todos os recursos.

## Verificar um projeto

Abra **Projeto → Verificar projeto / Compatibilidade** e clique em **Verificar agora**. A verificação ocorre em segundo plano, mantém a interface desenhando e pode ser cancelada. Fechar o editor solicita cancelamento e aguarda o trabalho antes do fluxo normal de fechamento. Durante o trabalho não é permitido trocar de projeto nem iniciar Testar.

A lista mostra arquivo, nível e motivo. Você pode salvar um relatório **TXT**. Ele descreve um ensaio dos arquivos em disco; repita depois de modificá-los. Edições não salvas não entram no relatório. O botão de cópia fica indisponível enquanto há edições pendentes.

São verificados:

- Manifesto, identidade, versões e nomes lógicos de cenas.
- Cenas, prefabs e exportações Blender JSON existentes na pasta, incluindo cenas fora do caminho inicial.
- GLB estático, PNG decodificável, personagem/vínculos de animação, WAV e limites do banco de áudio das cenas.
- Referências de comportamentos, transições, destinos e pontos de entrada. Transições inativas com destino inválido geram aviso; ativas geram erro.
- Origens de autoria e vínculos de prefab. Origem ausente/externa ou revisão de prefab diferente gera diagnóstico; as instâncias expandidas não são apagadas.
- Catálogo de modelos, presença/tamanho/hash dos arquivos registrados, última compilação privada e contrato do runtime que acompanha o editor.
- SHA-256 do runtime e das seis licenças obrigatórias. Isso verifica integridade do conjunto, não direitos de uso dos recursos adicionados pelo autor ou uma assinatura digital.

A verificação é **CPU e em disco**. Não carrega modelos ou shaders na GPU, não executa comportamentos e não substitui **Testar**, a pré-validação gráfica da distribuição ou a conferência humana de créditos/licenças. Arquivos binários soltos sem referência nas cenas não são todos importados/decodificados; o catálogo também é conferido quando existir.

Para um GLB, PNG ou WAV ausente, confira o caminho no relatório e abra **Projeto → Gestao e reparo de recursos**. Ali você pode localizar o arquivo, revisar os vínculos afetados e aplicar a correção. Para transições, escolha uma cena e um ponto de entrada válidos. Para um prefab alterado, revise os ajustes antes de atualizar a instância. [Reparar um arquivo movido](inicio-rapido.md#reparar-um-arquivo-movido).

## Atualizar preservando o original

1. Salve o projeto e execute a verificação. Resolva os erros e as dependências externas/ausentes de autoria antes de copiar.
2. Clique em **Criar cópia atualizada** e escolha uma **pasta nova, fora da pasta original**. Destinos existentes, internos ou que contenham o projeto original são recusados.
3. A engine copia os arquivos de autoria para uma pasta privada, normaliza as cenas/prefabs e valida o resultado. Somente após sucesso essa pasta recebe o nome final. Cancelamento, conflito de arquivos ou falha deixam o projeto original intacto.
4. Abra manualmente o manifesto da nova pasta. A operação mantém o projeto original aberto; não troca sua sessão em silêncio.
5. Teste as cenas, confira o resultado e use **Distribuir** para compilar/gerar um novo pacote. Conserve o original até considerar a atualização satisfatória.

A cópia mantém nomes/caminhos relativos, IDs dos objetos, título, versão do jogo, recursos, fontes locais, créditos e arquivos extras. Referências internas absolutas passam a apontar para a cópia. Prefabs que estavam sincronizados recebem a revisão correspondente aos bytes normalizados; os que já estavam desatualizados continuam exigindo revisão. O catálogo de modelos e as configurações de compilação/ícone são preservados quando presentes e válidos.

Um manifesto v1 recebe v2 com a **mesma identidade derivada**, agora explícita. Projetos v2 conservam sua identidade. A cópia é uma continuação do mesmo projeto e usa a mesma biblioteca de partidas, não uma nova identidade de jogo. A conversão dos formatos, por si só, não muda os IDs nem o conteúdo de mundo usado pela assinatura de progresso. Alterações posteriores de mundo/recursos podem tornar partidas incompatíveis; não há migração automática desses conteúdos.

Não são copiados caches de desenvolvimento, recuperações, travas ou runtimes privados. Pastas de primeiro nível `.engine`, `.git`, `.tools`, `.cache`, `build` e `dist` são excluídas; somente o catálogo e as configurações conhecidas são recriados em `.engine`, junto de um relatório da atualização. Saves do perfil não são movidos. O caminho local do código-fonte da engine continua uma configuração da máquina e pode precisar de ajuste.

Limites da primeira implementação: **20.000 entradas, 32 níveis de pastas e 512 MiB no conjunto da cópia**. Links/redirecionamentos para fora da pasta são recusados. A conferência de arquivos grandes usa leitura em blocos, sem carregar o arquivo inteiro na memória. Para conjuntos maiores, separe saídas de desenvolvimento e faça backup dos arquivos excedentes; origens referenciadas precisam continuar dentro do projeto. Um encerramento forçado pode deixar uma pasta `.engine-upgrade-…` incompleta; ela não foi publicada como projeto final. Confira seu conteúdo antes de removê-la. Não há conversão de versões futuras, importação universal de FBX ou migração de dados desconhecidos.

## Documentos inválidos e falhas de gravação

JSON com propriedades duplicadas, texto nulo, mais de 128 níveis, raiz incorreta, versão inválida ou dados que o gravador atual descartaria é recusado. O diagnóstico inclui o contexto do documento; o arquivo permanece intacto. Use uma versão compatível para dados futuros. Não reduza apenas o número de versão no arquivo: isso não converte os componentes.

Cenas e manifestos usam temporários exclusivos, confirmação dos bytes gravados e substituição atômica do arquivo no Windows. Um temporário antigo com o nome `cena.json.tmp` não é reutilizado nem apagado. Uma falha de publicação preserva o destino anterior e remove somente o temporário da tentativa; após liberar permissões/travas, é possível tentar novamente. CSVs e relatórios também usam publicação protegida e recusam extensões de projetos/recursos.

O salvamento do editor ainda prepara e relê cena/manifesto, compara revisões e conserva cópias anteriores durante a publicação conjunta. Se outra aplicação alterou o arquivo, reabra/compare antes de salvar; o editor não sobrescreve essa revisão silenciosamente. Se uma restauração também falhar, a mensagem informa onde ficaram as cópias. A atomicidade por arquivo não constitui uma garantia de transação de todos os arquivos contra queda de energia.

As cópias de recuperação mantêm o envelope próprio da T06. O leitor de recuperação valida esse envelope e entrega somente a cena ao leitor estrito, conservando a pasta-base das referências. Metadados duplicados também são recusados.

Para uma edição interrompida, use **Projeto → Recuperar edições**. Recuperação e salvamento explícito são coisas diferentes: restaurar traz a edição para conferência; não pressupõe aprovação para substituir o original. Veja [início rápido](inicio-rapido.md) e o histórico da T06 no [plano](tarefas.md).

## Linha de comando

As operações abaixo não abrem janela gráfica. Use caminhos entre aspas quando necessário:

```powershell
.\Editor.exe --check-project "D:\MeuProjeto\Projeto.engine.json" --report "D:\Relatorios\verificacao.txt"
.\Editor.exe --check-project "D:\MeuProjeto\Projeto.engine.json" --runtime "D:\DEV\GAME\tools\runtime\Jogo.exe"
.\Editor.exe --upgrade-project "D:\MeuProjeto\Projeto.engine.json" --copy-to "D:\MeuProjeto-atualizado"
```

Verificar retorna código **0** sem erros de dados, **2** quando o relatório contém erros e **1** para falhas de execução/argumentos. Avisos não equivalem a erro. Sem `--runtime`, a CLI verifica os dados do projeto e informa que o contrato do runtime não foi solicitado. O destino do relatório deve ter extensão TXT e pasta existente. Atualizar retorna 0 após publicar a cópia ou 1 em falha; não combina com criar, jogar ou exportar na mesma chamada.

O ciclo completo para começar um jogo continua no [início rápido](inicio-rapido.md): criar projeto → montar cenas/recursos → salvar/reabrir → Testar → verificar → distribuir. O detalhe da compilação está no [guia de distribuição](distribuicao.md).

## Verificação desta entrega

**Estado: Aguardando validação.** Versão 0.49.0 publicada. A [suíte completa](../.cache/t26/ctest-verified.log) passou **1.053/1.053 verificações em 43 grupos**, incluindo **193/193 fluxos gráficos**, em 229,35 segundos. A T26 acrescenta 39 verificações: 30 de dados/compatibilidade, seis de interface, duas do seletor e uma de exportação CSV. Incluem formatos v1–v16, saves/identidade legados, desconhecidos/duplicados, falhas de gravação, concorrência, cancelamento, cópia portátil e recuperação. A primeira rodada geral encontrou o envelope de recuperação incompatível com a leitura estrita; a correção foi verificada e a suíte inteira repetida com sucesso.

Os três executáveis, contrato e seis licenças publicados foram conferidos por SHA-256. A [execução publicada](../.cache/t26/smoke-execution.log) testou editor por 240 quadros, ilha por 12 e runtime externo por 240, com ícone, caminho Unicode e PATH restrito ao Windows; códigos 0 e CSVs de 240 amostras. O [ciclo de atualização](../.cache/t26/copy-smoke-execution.log) verificou, copiou, abriu/testou por 240 quadros, exportou e executou a cópia por mais 240, preservando identidade e hashes de todos os arquivos originais. Destino existente foi recusado.

A [captura do painel](../.cache/t26/qa-3/t26-verificacao.png) foi inspecionada. Os ensaios usam projetos temporários próprios; a demonstração de autoria e as partidas pessoais não foram alteradas. O fixture de fonte grande verifica cópia em blocos, sem afirmar compatibilidade com um arquivo Blender real. Windows limpo, outra GPU, Blender real e validações humanas restantes continuam previstos na T27, ainda não iniciada.

## Movimentação interrompida de um recurso

Reabra o manifesto do projeto no editor. Se a movimentação parou enquanto o arquivo de origem ainda existia, o editor verifica as revisões de todos os documentos envolvidos antes de restaurar as referências anteriores. Se a origem já foi removida, o editor verifica o destino e as revisões finais e conserva o movimento concluído.

Em caso de conflito, a mensagem identifica o arquivo divergente. Preserve uma cópia da pasta do projeto, incluindo `.engine/resource-move.json`, antes de conciliar a edição externa. O registro contém o texto anterior dos documentos afetados. Descartar esse registro por conta própria pode deixar referências divididas entre os dois caminhos.
