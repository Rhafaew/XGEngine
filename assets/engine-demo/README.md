# Exploração — demonstração integrada 0.46.1

Abra [Projeto.engine.json](Projeto.engine.json) no [Editor](../../Editor.exe), ou use **Demonstração integrada** na tela inicial. Para começar seu próprio jogo, copie esta pasta inteira antes de editar.

Praia e Floresta reúnem terreno contínuo, água, vegetação, luz/sombras, manequim animado, materiais editáveis, fontes/ações sonoras, mecanismos, coletáveis opcionais, caixa física, HUD e partidas independentes. Não há objetivo, contador obrigatório ou vitória.

## Roteiro

1. F5 inicia. Caminhe/corra, pule, agache e alterne a câmera. Confira apoio, animação e movimento na margem.
2. Experimente os itens próximos do início. Tab abre a bolsa; setas/Enter e mouse permitem reorganizar os 16 slots.
3. Use E no portal à frente para trocar de área. O controle de luz permite exercitar regras e áudio. Confira a caixa dinâmica após a queda.
4. F8 abre as partidas. Salve uma na Praia e outra na Floresta; carregue a primeira. Confira posição, câmera, bolsa, mecanismos e caixa. Exclua somente a cópia escolhida, confirmando a exclusão.
5. Alterne para outro programa durante o teste. Ao retornar, a pausa deve conservar a sessão; Continuar retoma. Parar devolve a autoria da cena.
6. Salve e reabra as edições. Exporte para uma pasta nova e mova a distribuição completa para fora da pasta do projeto. Confira os mesmos recursos no runtime.

As verificações automatizadas exercitam os fluxos de dados/GPU; avalie pessoalmente a naturalidade das animações, os níveis de áudio e o conforto dos controles. A instalação limpa e o fluxo real Blender pertencem à validação final planejada.

## Percurso de locomoção

Abra **Scenes/Percurso.scene.json** no editor e pressione **F5**. A partir da posição inicial, olhando para a frente, as faixas são:

- À esquerda, corra em curva pela rampa lilás de 18° e observe o apoio do pé do lado mais baixo.
- No bloco ocre de 1,25 m, aproxime-se e pule em direção à face. No degrau verde de 0,50 m, avance andando.
- No túnel azul de 1,45 m, entre agachado. Solte Ctrl sob o teto e continue até a saída para testar quando o personagem volta a ficar de pé.
- À direita, desça a margem até nadar e volte pelo mesmo caminho. Atrás do início, use a parede azul para testar a câmera de terceira pessoa em diferentes distâncias de zoom.

**C** alterna a câmera. Durante Testar, **F9** abre o diagnóstico de locomoção, **F10** pausa e **F11** avança um quadro. O contador **Sons de passo** em F9 acompanha os disparos de áudio. Para comparar os passos com a animação, marque **Solo** em **Passos** nas propriedades de áudio antes de iniciar Testar. O CSV inclui os contatos do clipe e a quantidade de sons de passo disparados em cada quadro. O ensaio automatizado começa cada estação na sua entrada e reproduz os comandos a 30, 60 e 144 FPS. Para registrar posição, velocidade, clipe, fase, contato dos dois pés e posição da câmera por quadro, execute na raiz do projeto:

```powershell
./build/Release/locomotion_course.exe .cache/percurso.csv
```

## Origem dos recursos

- Ambiente/modelos derivam das demonstrações existentes do projeto; a geração mantém suas malhas/materiais.
- Manequim e clips vêm do recurso Mixamo já integrado. Consulte [origem e condições](../character/README.md); não é CC0.
- Sons gravados CC0 de Fantozzi, TinyWorlds, Peludo e Thimras: [créditos e tratamento](../audio-natural/README.md). Ações têm volume reduzido; pássaros e água usam loops estéreo de 28,5 s. Passos acompanham os contatos dos pés no clipe de caminhada/corrida/agachamento; ao agachar ficam mais discretos. O som da margem é de um curso d'água, provisório para este ambiente.
- PNG vem dos recursos existentes do personagem anterior; fica como amostra opcional de importação. O cenário conserva seus materiais sólidos, sem repetir o atlas inteiro nas construções.

[create-engine-demo.py](../../scripts/create-engine-demo.py) reproduz os dados desta demonstração sem Blender, rede ou downloads novos. O guia atual está em [Início rápido](../../docs/inicio-rapido.md).
