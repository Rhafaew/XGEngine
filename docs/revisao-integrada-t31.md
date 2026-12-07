# Revisão integrada da base 0.50.0

| Área | Encontrado | Correção ou verificação |
|---|---|---|
| Comandos do editor | O menu Cena misturava operações de arquivo e criação de objetos de jogo. | **Adicionar** reúne mecanismo de exemplo, ponto de entrada e item coletável. Cada comando usa a operação existente com histórico. |
| Viewport | Ajustes ocasionais de encaixe e apoio ocupavam uma linha permanente. O ponto de entrada tinha dois desenhos sobrepostos. | **Precisao** reúne encaixe, passo, alinhamento e apoio. Mover, Girar e Escala continuam visíveis. Cada ponto de entrada tem uma única seta. |
| Inspetor | Com a largura inicial, as últimas categorias ficavam fora de vista. Combos de regras mostravam valores sem dizer o que controlavam. | A lista ao lado das abas dá acesso direto às seis categorias. As regras identificam evento, condição e objeto afetado. |
| Navegador | Projetos, arquivos Blender e JSON genéricos podiam receber a marca CENA. | Os cartões passam a distinguir PROJ, BLEND, JSON e CENA. |
| Documentação | Guias de uso ainda indicavam cenas até v16, indisponibilidade dos mapas normal/ORM e caminhos antigos de criação. | Guias atualizados para a v17 e para os comandos publicados. |

A organização segue a divisão do Blender em cabeçalho de área, ferramentas frequentes e painéis contextuais. Os comportamentos e seus parâmetros pertencem à engine. [Regiões do Blender](https://docs.blender.org/manual/en/3.5/interface/window_system/regions.html) · [Viewport 3D](https://docs.blender.org/manual/en/5.0/editors/3dview/introduction.html) · [Painéis contextuais](https://docs.blender.org/manual/en/latest/editors/3dview/sidebar.html).

## Alcance da revisão

A inspeção de código concentrou-se na interface, na edição de comportamentos, na representação de objetos e recursos e nos guias. A verificação dos demais subsistemas usou os grupos Release existentes, incluindo física, materiais, áudio, terreno, persistência, recuperação, exportação e ciclo entre processos. O teste gráfico de restauração de layout e o de recuperação manual usavam a posição anterior do menu Interface. As coordenadas dos cliques foram atualizadas mantendo as verificações dos resultados. [Execução final](../.cache/t31/final.log).

A aprovação de usabilidade depende de experimentar o editor. Outras GPUs, instalação limpa de Windows e integração com uma instalação real do Blender continuam fora da validação local.
