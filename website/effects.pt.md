# Ajustes e filtros

O motor traz **81 ajustes e filtros**. Um ajuste muda tom e cor; um filtro muda os próprios
pixels. Os dois trabalham na camada ativa, dentro da seleção quando existe uma, os dois mostram
uma prévia ao vivo antes de confirmar, e cada um confirmado é um único passo do histórico.

Cada entrada abaixo também é um comando. `openpixstudio-cli describe effect.<nome>` lista os
ajustes dele com as faixas, e `run` o aplica sem abrir a janela — veja a [linha de
comando](cli.md).

## Ajustes

Tom e cor, dos dois controles de brilho e contraste aos 38 ajustes da cor seletiva. A
**consulta de cores** também mora aqui: ela lê um arquivo `.cube` e o aplica como correção
(`effect.color_lookup`).

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Brilho/Contraste** | 2 | `effect.brightness_contrast` |
| **Níveis** | 6 | `effect.levels` |
| **Curvas** | uma curva | `effect.curves` |
| **Exposição** | 3 | `effect.exposure` |
| **Vibratilidade** | 2 | `effect.vibrance` |
| **Matiz/Saturação** | 4 | `effect.hue_saturation` |
| **Equilíbrio de cores** | 5 | `effect.color_balance` |
| **Preto e branco** | 8 | `effect.black_white` |
| **Filtro de fotos** | 3 | `effect.photo_filter` |
| **Temperatura e matiz** | 2 | `effect.temperature` |
| **Misturador de canais** | 18 | `effect.channel_mixer` |
| **Cor seletiva** | 38 | `effect.selective_color` |
| **Inverter** | aplica direto | `effect.invert` |
| **Posterizar** | 1 | `effect.posterize` |
| **Limiar** | 1 | `effect.threshold` |
| **Mapa de degradê** | 1 + cores | `effect.gradient_map` |
| **Dessaturar** | aplica direto | `effect.desaturate` |
| **Substituir cor** | 5 | `effect.replace_color` |
| **Sombras/Realces** | 8 | `effect.shadows_highlights` |
| **Tonalização HDR** | 7 | `effect.hdr_toning` |
| **Equalizar** | aplica direto | `effect.equalize` |
| **Tons automáticos** | aplica direto | `effect.auto_tone` |
| **Contraste automático** | aplica direto | `effect.auto_contrast` |
| **Cor automática** | aplica direto | `effect.auto_color` |

## Desfoque

Dez maneiras de perder detalhe de propósito, de um raio gaussiano simples a uma lente com
abertura própria, e as profundidades de campo falsas que a inclinação-deslocamento e o desfoque
de íris produzem.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Desfoque gaussiano** | 1 | `effect.gaussian_blur` |
| **Desfoque de caixa** | 1 | `effect.box_blur` |
| **Desfoque de movimento** | 2 | `effect.motion_blur` |
| **Média** | aplica direto | `effect.average` |
| **Desfoque radial** | 4 | `effect.radial_blur` |
| **Desfoque de superfície** | 2 | `effect.surface_blur` |
| **Desfoque inteligente** | 3 | `effect.smart_blur` |
| **Desfoque de lente** | 5 | `effect.lens_blur` |
| **Inclinação-deslocamento** | 5 | `effect.tilt_shift` |
| **Desfoque de íris** | 6 | `effect.iris_blur` |

## Nitidez

Nitidez é contraste nas bordas. A máscara de nitidez dá o raio e o limiar; a nitidez
inteligente acrescenta qual desfoque ela está desfazendo.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Tornar nítido** | 1 | `effect.sharpen` |
| **Máscara de nitidez** | 3 | `effect.unsharp_mask` |
| **Nitidez inteligente** | 6 | `effect.smart_sharpen` |

## Ruído

Pôr grão, e tirar. Poeira e riscos e remover manchas vão atrás de pontos soltos; reduzir ruído
trabalha nos canais.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Adicionar ruído** | 3 | `effect.add_noise` |
| **Mediana** | 1 | `effect.median` |
| **Reduzir ruído** | 4 | `effect.reduce_noise` |
| **Poeira e riscos** | 2 | `effect.dust_scratches` |
| **Remover manchas** | aplica direto | `effect.despeckle` |

## Pixelização

Juntar pixels em formas maiores: quadrados, cristais, pontos, retículas de meio-tom.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Pixelizar** | 1 | `effect.pixelate` |
| **Meio-tom em cores** | 4 | `effect.color_halftone` |
| **Cristalizar** | 1 | `effect.crystallize` |
| **Faceta** | aplica direto | `effect.facet` |
| **Fragmento** | aplica direto | `effect.fragment` |
| **Meia-tinta** | 1 | `effect.mezzotint` |
| **Pontilhar** | 1 + cores | `effect.pointillize` |

## Estilização

Efeitos que deixam a fotografia para trás: bordas, relevo, pintura a óleo, vinheta, vento.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Encontrar bordas** | aplica direto | `effect.find_edges` |
| **Entalhe** | 3 | `effect.emboss` |
| **Brilho difuso** | 3 | `effect.glow` |
| **Pintura a óleo** | 1 | `effect.oil_paint` |
| **Solarizar** | aplica direto | `effect.solarize` |
| **Vinheta** | 3 | `effect.vignette` |
| **Difusão** | 1 | `effect.diffuse` |
| **Extrusão** | 5 | `effect.extrude` |
| **Ladrilhos** | 3 + cores | `effect.tiles` |
| **Traçar contorno** | 2 | `effect.trace_contour` |
| **Vento** | 2 | `effect.wind` |

## Distorção

Os pixels ficam, a geometria se move: redemoinhos, ondas, coordenadas polares, uma esfera.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Redemoinho** | 1 | `effect.twirl` |
| **Pinçar/Esferizar** | 1 | `effect.pinch` |
| **Ondas** | 3 | `effect.wave` |
| **Coordenadas polares** | 1 | `effect.polar_coordinates` |
| **Ondulação** | 2 | `effect.ripple` |
| **Cisalhamento** | 2 | `effect.shear` |
| **Esferizar** | 2 | `effect.spherize` |
| **Ziguezague** | 3 | `effect.zigzag` |

## Renderização

Estes desenham em vez de mudar: nuvens, fibras, um reflexo de lente, iluminação com seus nove
ajustes.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Nuvens** | 3 + cores | `effect.clouds` |
| **Nuvens por diferença** | 3 + cores | `effect.difference_clouds` |
| **Fibras** | 2 + cores | `effect.fibers` |
| **Reflexo de lente** | 4 | `effect.lens_flare` |
| **Efeitos de iluminação** | 9 | `effect.lighting` |

## Outros

A caixa de ferramentas da caixa de ferramentas: passa-alta, deslocamento, mínimo e máximo, e
uma convolução personalizada que você escreve num núcleo 5×5.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Passa-alta** | 1 | `effect.high_pass` |
| **Deslocamento** | 3 | `effect.offset` |
| **Mínimo** | 1 | `effect.minimum` |
| **Máximo** | 1 | `effect.maximum` |
| **HSB/HSL** | 1 | `effect.hsb_hsl` |
| **Personalizado** | 27 | `effect.custom` |

## Vídeo

Dois velhos conhecidos de material entrelaçado.

| Efeito | Ajustes | Comando |
| --- | --- | --- |
| **Cores NTSC** | aplica direto | `effect.ntsc_colors` |
| **Desentrelaçar** | 2 | `effect.deinterlace` |

Estilos de camada, degradês, texto e a ferramenta de liquidificar não estão nesta lista: são
diálogos próprios, e o [guia de uso](user-guide.md) passa por eles.
