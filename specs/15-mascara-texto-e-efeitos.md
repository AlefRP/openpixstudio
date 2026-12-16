# 15 — Máscara de camada, texto reeditável, seleção e efeitos

Fluxos públicos de editores de imagem **[P]**; nomes, limites e implementação são do
OpenPix Studio **[A]**. Nenhum código, texto ou recurso de outro produto foi usado.

## Registro de efeitos **[A]**

Cada ajuste/filtro é um `PxEffectInfo` (`src/core/fx/`): identificador estável, nome,
grupo de menu e até 8 parâmetros (`PxParam`: tipo, limites, padrão, passo, unidade).
A interface monta menus (Imagem → Ajustes e Filtro → *grupo*) e diálogos pelo
catálogo (`qx_catalog`). Valores são limitados no núcleo (`px_param_clamp`).

São 40 efeitos. Ajustes: brilho/contraste, níveis (por canal), curvas (spline
monótona de Fritsch–Carlson **[P]**, por canal), exposição, vibratilidade,
matiz/saturação (com Colorir), equilíbrio de cores, preto e branco, filtro de fotos,
temperatura e matiz, inverter, posterizar, limiar, mapa de degradê, dessaturar,
equalizar, tons e contraste automáticos (corte de 0,1 % nas pontas). Filtros:
desfoque gaussiano, de caixa e de movimento; tornar nítido, máscara de nitidez,
passa-alta; ruído e mediana (algoritmo de Huang **[P]**); pixelizar; bordas, entalhe,
brilho difuso, pintura a óleo (Kuwahara **[P]**), solarizar, vinheta; redemoinho,
pinçar/esferizar, ondas, deslocamento; nuvens; mínimo e máximo (fila monótona **[P]**).

## Máscara de camada **[A]**

- 8 bits do tamanho do raster da camada: 255 mostra, 0 esconde. Multiplica o alfa na
  composição; desativada, fica guardada e não age.
- `mask_default` é o valor da área nova quando a camada cresce (0 ou 255).
- Criar a partir da seleção, revelar tudo ou ocultar tudo; inverter; preencher
  (respeita a seleção); carregar como seleção; aplicar (grava no alfa); excluir.
- Girar, espelhar, cortar, reamostrar e transformar levam a máscara junto.
  Mesclar abaixo e mesclar visíveis aplicam as máscaras e produzem camada comum.
- Camada bloqueada recusa todas as operações de máscara. Cada operação = um estado.

## Camada de texto **[A]**

- O Qt desenha o texto; o motor guarda os pixels e um JSON de origem (`PxBlob`,
  até 1 MB) com texto, fonte, tamanho, estilo, cor e alinhamento.
- Enquanto tiver origem, a camada recusa pintura, preenchimento e efeitos
  (mensagem orienta a rasterizar); mover, transformar a posição e máscara valem.
- Editar substitui pixels e origem num estado ("Editar texto"), preservando a
  posição. Rasterizar remove a origem. Girar/espelhar/reamostrar o documento
  rasterizam a camada (os pixels gerados deixam de corresponder ao texto).

## Modificar seleção **[A]**

Difusão (desfoque gaussiano da máscara), expandir e contrair (transformada de
distância euclidiana de Felzenszwalb–Huttenlocher **[P]**, cantos arredondados) e
borda (faixa centrada no contorno). Valores de 0,1 a 250 px. Seleção que some vira
"sem seleção" com aviso.

## Formato `.opx` versão 2 **[A]**

Igual à versão 1, mais um byte de extras por camada depois do PNG dos pixels:
bit 0 tem máscara, bit 1 máscara ativa, bit 2 tem origem. Com máscara: `mask_default`
(1 byte) e PNG de 1 canal do tamanho do raster. Com origem: tamanho (u32) e UTF-8 sem
byte zero. Documentos sem máscara nem texto continuam gravados na versão 1.
Versões futuras são recusadas com mensagem própria.

Testes: `tests/test_core_fx.c`, `tests/test_layer_ops.c`, `tests/test_qt_ui.py`.
