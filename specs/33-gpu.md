# 33 — GPU: canvas, desfoques e composição [A]

## Apresentação do canvas [A]

O contrato está em [08-interface.md](08-interface.md#apresentação-do-canvas-a). Em resumo:
documento, xadrez, réguas, grade, seleção e overlays usam o mesmo `paint_canvas` em
`CanvasBase` (`ui/components/canvas.py`); `CanvasGL` (`ui/components/canvas_gl.py`)
herda `QOpenGLWidget` e pinta na GPU quando há contexto OpenGL 2.0+. Sem contexto ou com
`OPENPIXSTUDIO_CANVAS=software` (também `cpu`, `off`, `0`, `false`), fica o `Canvas` em
`QWidget`. `--capture` usa o canvas CPU quando `OPENPIXSTUDIO_CANVAS` não está definido,
porque `QWidget::grab()` corrompe `QOpenGLWidget` com QPainter no Qt 6.12.

## Acelerador de efeitos [A]

O CPU é o oráculo e o único caminho obrigatório. Em `src/core/px_effect.c`,
`px_effect_run` pergunta antes ao gancho opcional `px_gpu_try_effect`; se o gancho
devolve false, o efeito segue pelo caminho normal.

- **Backend**: OpenCL 1.2 carregado em tempo de execução (`OpenCL.dll` no Windows,
  via `LoadLibraryA`/`GetProcAddress`; em outras plataformas o gancho devolve false).
  Não há dependência de compilação nem de pacote.
- **Registro**: `src/bridge/bridge.c` chama `bridge_gpu_install()` ao criar a ponte;
  `src/bridge/bridge_gpu.c` registra o gancho e a consulta de capacidade no núcleo.
  `bridge_gpu_release_cache()` solta os buffers de imagem em `qx_destroy`.
- **Efeitos atendidos**: desfoque gaussiano com sigma >= 2 (três desfoques de caixa) e
  desfoque de caixa, ambos com raio > 0 e raster com pelo menos 131072 pixels. Os
  kernels repetem a ordem de somas de `px_blur.c` (um item de trabalho por linha/coluna,
  acumulador `float`), a pré-multiplicação e a volta de `fx_common.c`, e o mesmo cálculo
  de raios de `gaussian_boxes`. A paridade com o CPU é conferida com tolerância de até
  1 nível por canal em `tests/test_gpu_compute.c` (diferença observada: 1 nível no máximo).
- **Prévia grande**: se a região da prévia tem pelo menos 4 000 000 de pixels e o
  acelerador suporta o efeito, `src/editor/preview.c` calcula a região inteira de uma vez
  (`px_effect_apply`) em vez dos blocos de 512 px; abaixo disso a prévia em blocos fica
  igual à do CPU. `px_gpu_prefers_whole` é o gancho de consulta.
- **Fallback**: sem OpenCL, sem GPU, falha de compilação dos kernels, falha de alocação,
  contexto perdido ou `OPENPIXSTUDIO_GPU_COMPUTE=0|off|false|cpu|software`, o gancho devolve
  false e o núcleo refaz no CPU; nenhum estado parcial chega ao documento.
- **Threads e memória**: contexto, fila, kernels e buffers em cache pertencem ao processo
  e são protegidos por um SRW lock; a prévia pode chamar o gancho de várias threads que as
  chamadas são serializadas. Os buffers em cache crescem até o maior raster usado e são
  liberados ao destruir a ponte.
- **Orçamento de VRAM**: o limite é 3/4 da memória global do dispositivo OpenCL
  (`CL_DEVICE_GLOBAL_MEM_SIZE`), ou `OPENPIXSTUDIO_GPU_VRAM_MB` quando definido. A soma dos
  buffers de entrada/saída e dos dois buffers float, incluindo o cache já reservado, precisa
  caber no orçamento; acima disso o gancho devolve false e o CPU assume (a consulta de
  prévia inteira também respeita o orçamento).
- **Invariantes**: a ABI `qx_*` não muda, o formato `.opx` não muda e o núcleo continua
  sem depender de Qt, OpenGL ou OpenCL; o gancho é opcional e pode ser nulo.

## Composição plana na GPU [A]

`px_composite_region` chama o gancho opcional `px_gpu_try_composite` para documentos
sem estrutura (sem grupos, ajustes ou estilos ativos), em regiões com pelo menos
2 000 000 px. `src/bridge/bridge_gpu.c` acumula em um buffer `float4` no dispositivo,
uma camada por vez, com um kernel OpenCL que repete `layer_source` e `px_blend_over`
de `px_composite.c`/`px_blend.c`: todos os 27 modos (inclusive Dissolver e os não
separáveis Matiz, Saturação, Cor e Luminosidade), opacidade, máscara de camada,
deslocamento, alfa não premultiplicado e a conversão `px_unit`/`px_byte`. A compilação
usa `FP_CONTRACT OFF` e divisão/raiz corretamente arredondada; a paridade com o CPU é
conferida com margem de até 1 nível por canal em `tests/test_gpu_compute.c`.

Documentos com estrutura continuam na composição em blocos do CPU (`px_composite.c`).
Buffers de acumulador, saída, camada e máscara são reaproveitados e entram no orçamento
de VRAM; qualquer falha ou efeito não suportado devolve false e o CPU compõe a região.

## Documentos maiores que a textura comum [A]

`PX_MAX_DIM` passou a 20000 px por lado (acima da textura OpenGL comum de 16384). Na
apresentação GPU, imagens com mais de 4096 px por lado são desenhadas em blocos de
4096 px com 1 px de folga na redução (`ui/components/canvas.py`, `CanvasBase._draw_image`),
para não exceder a textura máxima. O armazenamento continua denso e contíguo
(`PxRaster`), limitado pela RAM; tiles esparsos de armazenamento para documentos muito
maiores (escala PSB) continuam pendentes.

## Limites atuais [A]

- Só os dois desfoques acima; os demais efeitos continuam no CPU.
- A composição GPU cobre só documentos planos (sem grupos/ajustes/estilos) e regiões
  grandes; a composição estruturada segue em blocos no CPU.
- A leitura dos buffers pela GPU é síncrona (não há fila assíncrona). Documentos cujo
  raster não cabe no orçamento de VRAM caem no CPU.
- O carregador OpenCL é só do Windows; Linux/macOS ficam para a fatia de portabilidade.
- A composição em blocos (tiles) e documentos maiores que a textura máxima continuam
  pendentes no roadmap.
