# F2-T10 — Validação integrada da Fase 2

Ensaio local de 21/11/2026 com a engine 0.50.0, Windows x64 build 26300, GeForce RTX 5060 e OpenGL 3.3, driver NVIDIA 617.14.

## Entrega para experimentar

Abra o [projeto de exploração](../dist/F2-T10/Projeto/Projeto.engine.json) no editor ou extraia o [kit portátil](../dist/F2-T10/Kit-F2-T10.zip) inteiro. A cena inicial é a Praia. A tecla F coleta o item próximo e, em seguida, aciona o portal para a Floresta. A bolsa abre com Tab. O menu de pausa permite salvar, criar outra partida e carregar. O roteiro de validação acompanha o jogo em LEIA-ME.txt.

## Resultados observados

| Ensaio | Resultado |
| --- | --- |
| Autoria e distribuição | O fluxo do editor criou e salvou o projeto, reabriu, testou as duas cenas e exportou o jogo. A cópia editável entregue passou na verificação de projeto com 2 cenas, 13 recursos distintos, zero erros e zero avisos. |
| Entrada e progresso | Com a autoria fora do caminho original, o driver do runtime carregou o pacote movido. E deixou o item no chão. F coletou e acionou o portal. Outro processo restaurou a Floresta, dois itens, posição, câmera, corpo físico e volume. O retorno à Praia preservou a primeira visita. Uma partida corrompida foi recusada e a outra permaneceu disponível. |
| Interface e áudio | O runtime recebeu o aviso de interação com F no canto inferior direito e os ganhos de ambiente 0,50, passos 0,75 e interações 0,625. O banco sonoro e o personagem animado carregaram. O teste de progresso também recuperou o volume geral ajustado pelo jogador. |
| Executável portátil | Após extrair o ZIP fora do projeto, o verificador rodou o próprio Jogar.exe por 240 quadros com PATH restrito, validou as amostras do CSV, o contrato e as licenças. O ensaio de integração também detectou adulteração de uma licença. [Resultado do ZIP extraído](../dist/F2-T10/Evidencias/ZipExtraido/result.json) |
| Blender | Blender 5.3.0 executou o operador do add-on em duas revisões de um .blend. A segunda deslocou o objeto em X e alterou um vértice. A rotina de reimportação do editor preservou o ID e o nome local, aplicou a posição X = 3 e trocou o GLB. A cena foi salva, reaberta e o novo modelo carregou no renderizador. [Registro de reimportação](../dist/F2-T10/Evidencias/f2-t10-reimport.log) |

## Repetir a reimportação

Na raiz do projeto, use uma pasta de ensaio nova. O primeiro comando gera o arquivo Blender e os dois manifestos. O segundo verifica a reimportação usando as mesmas rotinas de documento e carregamento gráfico do editor.

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.3/blender.exe' --background --factory-startup --python-exit-code 1 --python tests/BlenderReimportFixture.py -- .cache/blender-ensaio
& ./build/Release/integration_journey.exe blender .cache/blender-ensaio/base.blender.json .cache/blender-ensaio/updated.blender.json .cache/blender-ensaio/reopened.scene.json
```

## Validações pendentes

- **Segundo Windows.** O acesso a máquinas virtuais foi recusado pelo Hyper-V nesta sessão. Em outra instalação sem ferramentas de desenvolvimento, extraia o ZIP, execute Validar.cmd e guarde o result.json que o verificador indicar. Jogue o percurso descrito no kit.
- **Avaliação humana.** Conferir a legibilidade do HUD durante o movimento, o conforto dos controles, o apoio dos pés em curvas e a relação entre som dos passos e ambiente. Registrar a ação e a cena ao relatar qualquer problema.

A F2-T10 aguarda essas validações. O planejamento de outra fase e a decisão sobre a versão 1.0 permanecem em aberto.
