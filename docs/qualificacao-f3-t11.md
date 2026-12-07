# F3-T11 — Qualificação de distribuição

**Qualificação aprovada pelo usuário em 23/11/2026.** O kit reúne o jogo, o percurso de locomoção, um projeto para atualizar em cópia, uma partida preparada na máquina de origem e as ferramentas de verificação. [Baixar o ZIP](../dist/F3-T11/Qualificacao-F3-T11.zip).

## Roteiro para repetir o ensaio externo

1. Extraia o ZIP inteiro em uma pasta local do segundo Windows x64. Execute **Validar.cmd**. O verificador informa a pasta do relatório mesmo se uma etapa falhar.
2. Abra **Jogo/Jogar.exe**, comece na Praia, colete com **F**, atravesse o portal e confira os itens com **Tab**. Na Floresta, salve, feche o jogo e carregue a partida pelo menu.
3. Na pasta do relatório, preencha **Avaliacao.txt** e devolva esse arquivo com **result.json**. Em caso de falha, inclua o log da etapa indicada. O verificador registra Windows, GPU e driver e usa uma biblioteca separada de partidas.

## Resultado local

No Windows x64 build 26300, com NVIDIA GeForce RTX 5060 e driver 617.14, o ZIP foi extraído fora do projeto e validado com Windows PowerShell 5.1. Passaram as sete etapas. O executável distribuído completou 240 quadros. O percurso passou nas cinco estações a 30, 60 e 144 Hz. A cópia atualizada preservou a identidade e a verificação por hash confirmou que os arquivos do projeto original permaneceram intactos. O driver de retomada conferiu a partida recebida e criou e reabriu outra em processos separados. [Relatório local](../dist/F3-T11/WindowsLocal/result.json).

O ensaio detectou que a assinatura da cena inicial podia depender da pasta do modelo de personagem. Os novos saves identificam esse recurso e os mapas de normal e ORM pelo conteúdo. Um save anterior à correção também foi carregado no caminho original. Para transferir uma partida antiga afetada, abra-a na instalação original com o runtime corrigido e salve novamente antes de transferir.

SHA-256 do ZIP: 12AE90F9768E51C35BF24AFBEC7191FE0463AC55425313EEC053A53091E7471D