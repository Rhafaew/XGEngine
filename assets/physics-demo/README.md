# Laboratório de colisões — T14

Abra [Projeto.engine.json](Projeto.engine.json) pelo Editor e use **Testar (F5)**.
WASD move; Shift corre; Espaço pula; Ctrl esquerdo agacha; C troca a câmera.

- À frente do início: passagem com dois pilares e vão livre, usando malha estática.
- Atrás da passagem: relevo ondulado com colisão nos triângulos reais.
- À esquerda: rampa de 30° usando caixa orientada.
- À direita: parede girada, sem bloquear os cantos vazios da caixa envolvente.
- Próximo do início: blocos de 25, 50, 75 e 125 cm. Os dois primeiros permitem subir andando; os demais exigem salto.

Selecione um objeto e acesse **Componentes → Colisão estática → Forma da colisão**.
Ative **Visualizar colisões** para ver os volumes/triângulos usados. A caixa laranja
da seleção continua sendo apenas o limite de enquadramento.

As três malhas GLB desta pasta são formas procedurais criadas para o projeto,
sem recursos externos. Esta cena não modifica a ilha original nem adiciona objetivos.
Veja o [guia da T14](../../docs/editor.md#t14--colisão-com-formas-e-superfícies-reais).
