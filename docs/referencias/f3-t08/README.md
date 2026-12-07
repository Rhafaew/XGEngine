# Referência visual do Percurso

Três quadros da cena Percurso, simulada a 60 Hz. A câmera observa o personagem de lado e de cima, com campo de visão de 48°. A luz, os materiais e as sombras são os gravados na cena. Use o mesmo enquadramento ao comparar mudanças de iluminação, escala ou animação.

## Corrida em curva

![Corrida na rampa](curve.png)

Observe o espaço entre as pernas, a inclinação do tronco e a sombra sob o pé de apoio. O piso violeta ajuda a distinguir a silhueta azul do personagem. A sombra indica a direção da luz.

## Salto no bloco de 1,25 m

![Salto junto à borda do bloco](block.png)

Use a face vertical e a borda do bloco como referências de escala. Compare a altura dos pés com a borda e veja como a sombra passa do chão para a plataforma.

## Entrada na água

![Passagem da rampa para a água](water.png)

Compare a leitura do fundo pela superfície e o contraste do personagem com a água. Esta estação usa uma rampa sólida. Para conferir a margem esculpida de uma grade de alturas, use o pincel em Ambiente e percorra o limite entre solo seco e submerso.

Para repetir as capturas na raiz do projeto, execute uma compilação Release e rode:

~~~powershell
./build/Release/locomotion_course.exe --referencia .cache/comparacao-visual
~~~