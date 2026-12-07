# Validação integrada — T27

Esta tarefa confere a base **0.49.0** e prepara a próxima fase. Por orientação do usuário, não encerra o projeto, não declara a engine pronta e não consolida a versão 1.0. O nome e o número da T27 são preservados no [plano](tarefas.md).

## O que o ensaio faz

O [fluxo do editor](../tests/IntegrationWorkflows.inl) cria um projeto pelo botão da tela inicial, popula um cenário de ensaio pelo modelo de documentos do editor, salva, exercita criação/desfazer/refazer, fecha/reabre, joga, coleta em duas áreas, salva progresso, verifica o projeto e gera a distribuição pelo botão real. O seletor nativo é substituído por respostas de teste; os componentes são preparados programaticamente, portanto isso não comprova a usabilidade de todos os campos do inspetor.

O cenário contém personagem animado, GLB estático, material com PNG, iluminação, terreno, água, áudio, corpo dinâmico, comportamentos, transições e interface. É uma montagem técnica pequena, sem objetivo imposto, não uma melhoria artística da demonstração. As fontes vêm de recursos já existentes; os créditos do manequim/áudio continuam aplicáveis.

O [coordenador](../tests/IntegrationTests.ps1) move o pacote para outro caminho Unicode e muda a pasta de autoria de lugar, tornando os caminhos antigos indisponíveis. Depois inicia três processos independentes do [driver do núcleo do runtime](../tests/IntegrationJourney.cpp):

1. Jogar/coletar, mover um item na bolsa, viajar e gravar duas partidas independentes.
2. Tentar carregar uma dessas partidas temporariamente corrompida; conferir diagnóstico e preservação da sessão/arquivo/outra partida. O coordenador restaura somente o arquivo de teste que alterou.
3. Reabrir e carregar a partida válida, conferir área, posição, câmera, volume, corpo físico e inventário, retornar à primeira área, conferir luz/comportamento/coleta sem duplicação e cancelar/confirmar uma exclusão isolada.

O driver usa `SceneGame`, renderização e controles de teclado da engine, em processos separados; não substitui o executável distribuído nem injeta novos comandos no jogo final. Por último, o **executável real do pacote** roda por 240 quadros, de outro diretório, com PATH restrito ao Windows e salvamentos isolados. Relatório JSON, log, PNG e CSV registram o resultado. O smoke do executável real não joga automaticamente esse percurso: a interação é coberta pelo driver e precisa também de avaliação humana no pacote.

Os testes usam pastas próprias; não leem nem removem partidas pessoais. Os ensaios da suíte são limpos somente depois de validar o limite da pasta temporária. Para conservar evidências e o projeto gerado:

```powershell
.\tests\IntegrationTests.ps1 `
  -Workflow "$PWD\build\Release\editor_workflow_tests.exe" `
  -Journey "$PWD\build\Release\integration_journey.exe" `
  -PackageCheck "$PWD\scripts\Test-GamePackage.ps1" `
  -EvidenceDirectory "D:\Ensaios\T27-novo"
```

A pasta de evidências precisa ser nova. O ensaio entra na suíte como `integrated_lifecycle`; o fluxo do editor também roda na suíte normal de interface. Compilação/configuração de origem continuam descritas em [distribuição](distribuicao.md).

## Repetir em outra instalação Windows

Copie a **pasta inteira do jogo** e o [script portátil Test-GamePackage.ps1](../scripts/Test-GamePackage.ps1) para a outra máquina. O script usa PowerShell e ferramentas padrão do Windows, não CMake, Blender, Python ou o código-fonte da engine. Abra PowerShell e execute com caminhos próprios:

```powershell
& "D:\Ensaios\Test-GamePackage.ps1" `
  -Package "D:\Jogos\Meu jogo" `
  -ReportDirectory "D:\Ensaios\Relatorio-novo"
```

O script não modifica o pacote. A pasta de relatório deve ser nova e externa a ele. Confere o hash do executável e as seis licenças, inicia o runtime com biblioteca de saves isolada, aguarda até 120 segundos e confere quantidade/valores das amostras. O runtime também faz sua validação completa de contrato/dados. Em falha, o JSON indica o motivo e os logs permanecem disponíveis. Isso não é assinatura digital nem comprovação de direitos sobre os recursos do jogo.

O JSON registra máquina, Windows, arquitetura, versão da engine, identificação OpenGL disponível e resultado. Identificação da máquina é informação local: revise o relatório antes de compartilhar. Rodar com PATH restrito no computador de desenvolvimento não comprova instalação limpa nem outra GPU.

Depois rode o jogo normalmente e confira:

| Verificação humana | Resultado esperado |
|---|---|
| Caminhar/correr/agachar/pular em terreno e margem | Contato coerente, controle confortável e animações sem torções evidentes. |
| Trocar câmera e ajustar zoom | Visibilidade utilizável e continuidade do movimento. |
| Interagir, coletar e reorganizar a bolsa | Estado correto, 16 slots e nenhuma missão/contagem obrigatória. |
| Viajar e voltar | Itens removidos e mecanismos preservados, sem duplicação. |
| Salvar em duas áreas; fechar e carregar | Retomar a partida escolhida, incluindo posição, câmera, inventário e estado do mundo. |
| Excluir uma partida e abrir outra | Só a partida confirmada é removida. |
| Perder/retomar foco e usar Esc | Pausa previsível, sessão preservada, menu abre/fecha. |
| Ouvir passos, sons posicionais e ambiente | Volume confortável, contatos sincronizados e ausência de cortes/estalos perceptíveis. |
| Mover a pasta inteira do pacote | Continuar abrindo sem depender dos caminhos da autoria. |

Registre versão do pacote, Windows/GPU, resolução, passos exatos e esperado/observado. Na demonstração integrada, siga também o [roteiro das duas áreas](../assets/engine-demo/README.md). Não use os testes para aprovar automaticamente aparência/animação/áudio. O fluxo Blender real exige ainda exportar/reimportar um arquivo próprio, conservar ajustes e conferir o pacote.

## Resultado desta entrega

**Aguardando validação.** A [suíte completa](../.cache/t27/ctest-final.log) passou **44/44 grupos, 1.060 verificações**, incluindo **194/194 fluxos gráficos**, em 141,46 segundos. Foram acrescentados um fluxo e seis etapas de integração. O [grupo integrado repetido após os ajustes de portabilidade](../.cache/t27/integration-powershell-final.log) passou novamente, com 6/6 etapas em 19,30 segundos. O [ensaio preservado](../.cache/t27/integrated-verified.log) conserva o projeto técnico, o pacote movido e os logs das fases.

A montagem inicial do ensaio foi corrigida para usar nomes lógicos com extensão JSON e respeitar a proteção temporal dos portais. Não foi necessário mudar o núcleo do jogo. O teste real no Windows PowerShell 5.1 revelou duas diferenças no script: disponibilidade de Get-FileHash no ambiente herdado e ExitCode nulo sem retenção do handle. O verificador passou a usar SHA-256 do .NET e reter o handle antes de esperar; depois foi testado novamente no 5.1 e no grupo integrado. Esse cuidado foi registrado nas instruções do projeto.

O [kit ZIP](../dist/Kit-Validacao-T27-0.49.0.zip) (~25 MiB) inclui a demonstração Praia/Floresta, licenças, verificador, **Validar.cmd** e instruções. É a demonstração atual exportada, separada do cenário técnico dos testes. Extraia a pasta inteira, execute Validar.cmd para registrar o smoke e abra Jogo/Jogar.exe para a avaliação humana. O ZIP final foi extraído fora do workspace: [42 arquivos idênticos por hash e execução no Windows PowerShell padrão aprovada](../.cache/t27/zip-final.log), com [log da validação](../.cache/t27/final-zip-windows.log). A autoria foi preservada. Não há mudança de formatos, versão 1.0 ou alterações funcionais no núcleo nesta entrega.

**Pendências:** Windows externo/limpo, outra GPU, Blender real e aceitação humana permanecem pendentes até execução comprovada. O teste local usou NVIDIA GeForce RTX 5060, OpenGL 3.3/driver 617.14; isso descreve somente a máquina deste ensaio. A consolidação 1.0 foi adiada explicitamente. Na entrega da T27 foram propostas T28 modularização/contratos, T29 recursos/reparo e T30 materiais/coerência visual. Consulte a situação atual no [plano de tarefas](tarefas.md).
