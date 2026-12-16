# 02 — Documento e camadas

## Documento **[A]**

| Campo | Tipo | Regra |
| --- | --- | --- |
| largura, altura | inteiro | 1..20000 px (acima da textura OpenGL comum de 16384 px; na apresentação GPU imagens grandes são desenhadas em blocos; o armazenamento continua denso e limitado pela RAM) |
| resolução | real | pixels por polegada; padrão 72; só metadado |
| camadas | lista ordenada | índice 0 = camada de baixo; nunca vazia |
| camada ativa | índice | alvo das ferramentas e comandos |
| seleção | máscara 8 bits do tamanho do documento, ou nenhuma | ver ficha 04 |

“Nenhuma seleção” significa que **tudo** é editável.

## Camada **[A]**

| Campo | Regra |
| --- | --- |
| id | inteiro único no documento; não muda ao reordenar |
| nome | até 63 bytes UTF-8 |
| visível | camadas ocultas não entram na composição |
| bloqueada | impede pintura, filtros, ajustes e movimentação |
| opacidade | 0..1 (interface em %) |
| modo de mesclagem | um dos 27 modos da ficha 03 |
| deslocamento (x, y) | posição do canto do raster da camada no documento |
| pixels | raster RGBA próprio; pode ser maior que o documento ou ficar parcialmente fora dele |

Pixels fora da área do documento **são preservados** ao mover a camada **[A]**. Antes de pintar, o
raster é expandido para cobrir o documento inteiro (área nova transparente).

## Operações de camada **[A]**

| Operação | Efeito |
| --- | --- |
| Nova camada | camada transparente do tamanho do documento, acima da ativa; vira a ativa; nome “Camada N” |
| Duplicar | cópia acima da original, nome “`<nome>` cópia” |
| Excluir | remove a ativa; se for a única, não faz nada |
| Subir / Descer | troca de posição com a vizinha |
| Mesclar abaixo | compõe a ativa sobre a de baixo (respeitando modo e opacidade) e remove a ativa |
| Achatar imagem | compõe todas as visíveis sobre branco numa única camada “Fundo” |
| Propriedades | nome, visível, bloqueada, opacidade, modo |

## Operações de imagem **[A]**

| Operação | Efeito |
| --- | --- |
| Tamanho da imagem | reamostra todas as camadas na mesma proporção; filtros: vizinho mais próximo, bilinear, bicúbico (Keys, a = −0,5 **[P]**) |
| Tamanho da tela | muda a área do documento sem reamostrar; âncora em 3×3 posições; as camadas mantêm os pixels e têm o deslocamento ajustado |
| Girar 90° horário / anti-horário / 180° | gira o documento inteiro (camadas, deslocamentos e seleção) |
| Espelhar horizontal / vertical | espelha o documento inteiro |
| Cortar | reduz o documento a um retângulo (a seleção atual ou o retângulo da ferramenta Corte) |
| Espelhar camada | espelha só a camada ativa em torno do centro do documento |

Reamostragem **[P]**: filtro separável aplicado em alfa pré-multiplicado (evita franjas escuras); na
redução o suporte do filtro é ampliado pela razão de escala (equivale a média de área).
