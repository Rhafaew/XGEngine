# Terreno editável — T16

Abra [Projeto.engine.json](Projeto.engine.json) pelo [Editor](../../Editor.exe).
A cena tem um terreno de 32 × 32 metros, duas colinas suaves, uma depressão,
um caminho pintado e duas caixas físicas para conferir o contato com a superfície.

1. Em **Propriedades**, role até **Terreno editável** e abra a seção.
2. Ative **Editar com pincel**, escolha **Elevar**, **Abaixar**, **Suavizar** ou **Pintar**.
3. Ajuste raio e intensidade; arraste o botão esquerdo sobre o terreno. O círculo
   amarelo indica a área do pincel. Objetos com colisão à frente bloqueiam a edição através deles.
4. Solte para confirmar o gesto; **Esc** cancela e **Ctrl+Z** desfaz um gesto completo.
5. Botão do meio orbita; Shift+meio desloca e scroll aproxima/afasta. **Home** enquadra
   a cena inteira, incluindo o terreno. Desative o pincel para selecionar objetos.
6. **Salvar** preserva alturas e cores; **F5** testa caminhada, salto, câmera e corpos
   sobre o relevo. Parar o teste restaura a cena de edição. A exportação inclui o terreno.

Para criar seu próprio terreno: abra uma cena, remova o piso que ocuparia o mesmo lugar
e use **Propriedades → Terreno editável → Criar terreno**. Defina a quantidade de células
e o espaçamento antes de criar. Um pincel muito menor que o espaçamento pode não alcançar
um vértice; aumente o raio nesse caso. A origem pode ser deslocada depois.

A pintura mistura cores de superfície por vértice, com presets Grama/Terra/Areia/Rocha;
não inclui texturas em camadas. O terreno é uma superfície de alturas sem cavernas,
paredes verticais ou espessura lateral. Nesta entrega, a edição ocorre no editor.
Água e integração da ilha pertencem à T17.

As formas de relevo e a pintura são dados procedurais próprios. Os dois cubos GLB vêm
do [laboratório de física](../physics-lab/README.md), também procedurais, sem recursos externos.
