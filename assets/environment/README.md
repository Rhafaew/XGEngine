# Modelos de ambiente — T17

[Arvore.glb](Arvore.glb) e [Rocha.glb](Rocha.glb) são recursos procedurais próprios,
sem modelos, texturas ou serviços externos. As formas arredondadas seguem a linguagem
visual da ilha original. O [gerador](../../scripts/create-environment-assets.py) usa
apenas a biblioteca padrão do Python.

No editor, use **Propriedades → Ambiente natural → Adicionar árvore/rocha**.
O recurso entra na biblioteca do projeto e a instância é apoiada perto do início do jogador.
Árvores usam uma caixa orientada estreita para o tronco; as copas são visuais.
Rochas usam a superfície estática real. Ambos podem ser movidos, duplicados, ter materiais
ajustados e participar de prefabs. Não há distribuição automática ou crescimento.

Para distribuir o editor, preserve esta pasta de modelos junto do programa. Jogos
exportados recebem suas próprias cópias dos recursos utilizados.
