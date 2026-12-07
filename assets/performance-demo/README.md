# Referência T25 — 2.000 modelos

Abra [Projeto.engine.json](Projeto.engine.json) no editor. A cena tem 2.000 instâncias de uma única caixa GLB, mais um chão. Os blocos não têm colisão, para isolar a carga visual; o chão permite testar o personagem. Não há objetivo, coleta ou áudio.

Use **Inspeção / F7** para acompanhar quadros e recursos. Enquadre com Home, orbite ou teste com F5. Alterar a câmera altera a quantidade de modelos visíveis e o custo. Para comparar, mantenha câmera/resolução/opções iguais e limpe as amostras após o aquecimento. A cena pode ser exportada pelo fluxo normal Distribuir.

O [ensaio automatizado](../../tests/PerformanceRenderTests.cpp) usa apenas as 2.000 caixas, câmera fixa e 1280 × 720, sem física/personagem/interface/sombras/vsync. Seus tempos não representam diretamente o modo Testar. [Método, metas e resultados](../../docs/desempenho.md).

O GLB é uma primitiva gerada pelo próprio projeto, sem recurso externo. O projeto foi criado pela API da engine; o ensaio aceita `--create-project pasta-nova` para gerar outra cópia, sem sobrescrever esta.
