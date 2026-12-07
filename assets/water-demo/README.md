# Margens e água — T17

Abra [Projeto.engine.json](Projeto.engine.json) pelo [Editor](../../Editor.exe).
A cena tem terreno editável, uma praia em declive, água cercando a ilha,
sete árvores e cinco rochas. Não há objetivo de coleta.

1. Abra **Propriedades → Água e margem** para editar nível, centro X/Z, tamanho,
   cores rasa/profunda, opacidade, ondulação e espuma. A seção **Locomoção na água**
   ajusta a profundidade de flutuação e as velocidades.
2. Pressione **F5**. Caminhe em direção ao litoral: primeiro o personagem anda na água
   rasa, depois nada. **WASD** move, **Shift** acelera e **Espaço mantido** eleva um pouco
   a flutuação. Volte pela encosta da praia para sair da água.
3. **C** troca a câmera. Quando a câmera fica submersa, recebe uma tonalidade aquática.
4. Pare o teste para editar o terreno e a margem com os pincéis da T16. A água não é
   um apoio sólido e não bloqueia a pintura ou a colocação de objetos.
5. Em **Ambiente natural**, acrescente árvores/rochas; posicione com M/R/E, duplique
   ou crie prefabs. A colisão das árvores corresponde ao tronco.
6. **Salvar** preserva ambiente e parâmetros; **Exportar jogo** leva a mesma cena,
   recursos e mecânicas para uma pasta independente.

Há uma área de água retangular por cena. O terreno e os modelos ocultam a superfície
onde ficam acima dela; a espuma acompanha o fundo do terreno de alturas. Ondas são
visuais e o nível físico é constante. Esta entrega inclui a flutuação do personagem;
corpos dinâmicos ainda afundam. Não há correntes, mergulho controlado ou oxigênio.

O terreno/pintura e os [modelos naturais](../environment/README.md) são procedurais
próprios. A ilha original continua disponível pelo executável principal.
