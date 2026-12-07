# Laboratório de interações — T19

Abra [Projeto.engine.json](./Projeto.engine.json) pelo editor e pressione **F5**.

- A mira começa sobre o interruptor à frente. **E** alterna a luz amarela e toca um clique. As duas regras usam o estado anterior: desligado → acender; ligado → apagar.
- Caminhe para a marca azul à esquerda, aproximadamente X=-3/Z=0. Entrar acende a luz azul; sair apaga. A área é um sensor e não vira parede.
- **F6** mostra os eventos recentes e o estado do mecanismo. **Esc** encerra o teste; testar novamente restaura o estado inicial.
- Para editar, selecione o interruptor ou a área na hierarquia e abra **Objeto → Componentes → Comportamento**. As regras escolhem evento, condição, ações e alvos por identificador. Você pode renomear os objetos.
- Salve e use **Cena → Exportar jogo**. Os comportamentos e o WAV acompanham o pacote, sem depender do editor ou da pasta original.

Para experimentar no seu projeto, **Cena → Adicionar exemplo de mecanismo** cria um interruptor e uma luz à frente do início do jogador, em uma única ação de desfazer. Ajuste a posição conforme o terreno. Nenhum exemplo acrescenta objetivo, contador ou vitória.

Geometria e clique são recursos próprios provisórios. O clique deriva do [áudio sintetizado da T18](../audio-demo/README.md); não há samples externos. O [gerador da demonstração](../../scripts/create-behavior-demo.py) reconstrói os arquivos de exemplo, sobrescrevendo apenas esta demonstração.

Veja [configuração, diagnóstico e limites](../../docs/editor.md#t19--comportamentos-e-eventos-configuráveis). Progresso entre sessões será tratado na T22.
