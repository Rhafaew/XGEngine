# Materiais da referência

Gerados pela ferramenta integrada `image_gen`, sem CLI/API externa.
A imagem fornecida pelo usuário orientou a direção de arte. O pedido de geração
usou a descrição dos materiais abaixo; não produziu um modelo 3D automaticamente.

Saída original preservada em [materials-reference.png](./materials-reference.png).
[character_outfit.py](../../scripts/character_outfit.py) amostra esses quatro
materiais, ajusta a paleta e monta o atlas dos acessórios em
[canvas.png](./canvas.png). A roupa usa pintura UV incorporada ao corpo.

Prompt enviado, sem alterações:

> Use case: stylized-concept. Asset type: actual flat diffuse material texture atlas for a 3D adventure game character's UV clothing and bag, not concept art. Create one 2048 by 2048 square image divided into EXACTLY four equally sized square quadrants, edge to edge, no gaps or borders. Upper left quadrant: worn warm ivory/beige coarse linen shirt fabric, dense fine visible irregular flax weave and subtle age staining. Upper right quadrant: dark muted olive-brown homespun vest fabric, old rugged heavy woven cloth with fine crosshatch, softly worn thread, consistent color. Lower left quadrant: weathered medium dark earthy umber brown trouser fabric, dense rustic woven coarse cloth. Lower right quadrant: warm medium chestnut brown worn satchel leather, fine natural pores, subtle creases and abrasions, no folds, no seams. All are uniformly lit straight-on flat TEXTURES, micro surface detail only, physically plausible matte diffuse colors, no shadows, no highlights, NO perspective, NO objects or clothes or human figure, no buttons, buckles, logos, text or labels, no transparent background. Adjacent quadrant colors must remain distinct with crisp edges exactly at 50 percent x and y. Texture detail should be subtle and fine scale suitable for mapping across an entire garment. Painterly realism suitable for a weathered rustic fantasy explorer wearing beige linen shirt, dark olive vest, brown pants and a leather crossbody satchel.
